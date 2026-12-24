#pragma once

#include <string>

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

// Escape XML special characters (&, <, >, ", ')
std::string xml_escape(const std::string& s);

// Hex-encode raw bytes as uppercase ASCII hex (for WLANProfile <SSID><hex>)
std::string to_hex_upper(const std::string& bytes);

// Validate and generate a complete Windows WLANProfile v1 XML document
// suitable for WlanSetProfile() on Windows 8, 8.1, 10, and 11.
// Returns empty string if validation fails (e.g., empty SSID, SSID > 32 bytes,
// or passphrase < 8 / > 63 chars for WPA2/WPA3).
std::string generate_wlan_profile_xml(const WifiProfileSpec& spec, std::string* error_out = nullptr);

} // namespace w32b
