#include "w32b/wifi_xml.h"

#include <sstream>

namespace w32b {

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

} // namespace w32b
