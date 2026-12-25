#include "w32b/snapshot.h"
#include "w32b/uri.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace w32b {

namespace {

std::string current_timestamp_compact() {
    std::time_t now = std::time(nullptr);
    std::tm tm_buf = {};
#ifdef _WIN32
    localtime_s(&tm_buf, &now);
#else
    localtime_r(&now, &tm_buf);
#endif
    char buf[32] = {};
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d_%02d%02d%02d",
                  tm_buf.tm_year + 1900, tm_buf.tm_mon + 1, tm_buf.tm_mday,
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
    return buf;
}

std::string sanitize_label(const std::string& label) {
    std::string out;
    out.reserve(label.size());
    bool prev_dash = false;
    for (unsigned char c : label) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(c));
            prev_dash = false;
        } else if (c == ' ' || c == '-' || c == '_' || c == '/') {
            if (!out.empty() && !prev_dash) {
                out.push_back('-');
                prev_dash = true;
            }
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty()) out = "Manual-Snapshot";
    if (out.size() > 48) out.resize(48);
    return out;
}

bool ensure_dir_exists(const std::string& dir) {
    if (dir.empty()) return false;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wdir(static_cast<size_t>(wlen - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, dir.c_str(), -1, &wdir[0], wlen);
    // Create nested components cleanly
    for (size_t i = 0; i < wdir.size(); ++i) {
        if ((wdir[i] == L'\\' || wdir[i] == L'/') && i > 2) {
            std::wstring sub = wdir.substr(0, i);
            CreateDirectoryW(sub.c_str(), nullptr);
        }
    }
    CreateDirectoryW(wdir.c_str(), nullptr);
    DWORD attr = GetFileAttributesW(wdir.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
    std::string cur;
    for (size_t i = 0; i < dir.size(); ++i) {
        cur.push_back(dir[i]);
        if (dir[i] == '/' && i > 0) {
            mkdir(cur.c_str(), 0755);
        }
    }
    mkdir(dir.c_str(), 0755);
    struct stat st = {};
    return (stat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
#endif
}

std::string join_path(const std::string& dir, const std::string& name) {
    if (dir.empty()) return name;
    char sep =
#ifdef _WIN32
        '\\';
#else
        '/';
#endif
    if (dir.back() == '/' || dir.back() == '\\') return dir + name;
    return dir + sep + name;
}

} // namespace

std::string make_snapshot_filename(const std::string& label, const std::string& ts_override) {
    std::string ts = ts_override.empty() ? current_timestamp_compact() : ts_override;
    return ts + "_" + sanitize_label(label) + ".w32b";
}

bool parse_snapshot_filename(const std::string& filename, std::string& out_timestamp, std::string& out_label) {
    std::string lower = to_lower_ascii(filename);
    if (lower.size() < 22 || lower.substr(lower.size() - 5) != ".w32b") return false;
    // Expected prefix: YYYYMMDD_HHMMSS_
    if (filename[8] != '_' || filename[15] != '_') return false;
    for (int i : {0,1,2,3,4,5,6,7,9,10,11,12,13,14}) {
        if (!std::isdigit(static_cast<unsigned char>(filename[static_cast<size_t>(i)]))) return false;
    }
    out_timestamp = filename.substr(0, 4) + "-" + filename.substr(4, 2) + "-" + filename.substr(6, 2) +
                    " " + filename.substr(9, 2) + ":" + filename.substr(11, 2) + ":" + filename.substr(13, 2);
    std::string raw = filename.substr(16, filename.size() - 16 - 5);
    for (char& c : raw) {
        if (c == '-' || c == '_') c = ' ';
    }
    out_label = raw.empty() ? "Snapshot" : raw;
    return true;
}

bool save_snapshot_bundle(const std::string& snapshots_dir,
                          const std::string& label,
                          const PortableProfile& prof,
                          std::string* out_full_path,
                          const std::string& ts_override) {
    if (!ensure_dir_exists(snapshots_dir)) return false;
    std::string fname = make_snapshot_filename(label, ts_override);
    std::string full = join_path(snapshots_dir, fname);
    if (!save_portable_profile_file(full, prof)) return false;
    if (out_full_path) *out_full_path = full;
    return true;
}

std::vector<SnapshotMeta> list_snapshot_bundles(const std::string& snapshots_dir) {
    std::vector<SnapshotMeta> out;
    if (snapshots_dir.empty()) return out;

#ifdef _WIN32
    std::string pat = join_path(snapshots_dir, "*.w32b");
    int wlen = MultiByteToWideChar(CP_UTF8, 0, pat.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return out;
    std::wstring wpat(static_cast<size_t>(wlen - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, pat.c_str(), -1, &wpat[0], wlen);

    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW(wpat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            int ulen = WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, nullptr, 0, nullptr, nullptr);
            if (ulen <= 1) continue;
            std::string fn(static_cast<size_t>(ulen - 1), '\0');
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, &fn[0], ulen, nullptr, nullptr);
            SnapshotMeta m;
            m.filename = fn;
            m.full_path = join_path(snapshots_dir, fn);
            if (!parse_snapshot_filename(fn, m.timestamp, m.label)) {
                m.timestamp = "Unknown";
                m.label = fn;
            }
            out.push_back(m);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
#else
    DIR* d = opendir(snapshots_dir.c_str());
    if (d) {
        while (struct dirent* ent = readdir(d)) {
            std::string fn = ent->d_name;
            if (fn.size() < 6 || to_lower_ascii(fn.substr(fn.size() - 5)) != ".w32b") continue;
            SnapshotMeta m;
            m.filename = fn;
            m.full_path = join_path(snapshots_dir, fn);
            if (!parse_snapshot_filename(fn, m.timestamp, m.label)) {
                m.timestamp = "Unknown";
                m.label = fn;
            }
            out.push_back(m);
        }
        closedir(d);
    }
#endif

    // Newest first (lexicographic descending on YYYYMMDD_HHMMSS prefix)
    std::sort(out.begin(), out.end(), [](const SnapshotMeta& a, const SnapshotMeta& b) {
        return a.filename > b.filename;
    });
    return out;
}

bool delete_snapshot_bundle(const std::string& full_path) {
    if (full_path.empty()) return false;
#ifdef _WIN32
    int wlen = MultiByteToWideChar(CP_UTF8, 0, full_path.c_str(), -1, nullptr, 0);
    if (wlen <= 0) return false;
    std::wstring wp(static_cast<size_t>(wlen - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, full_path.c_str(), -1, &wp[0], wlen);
    return DeleteFileW(wp.c_str()) != FALSE;
#else
    return std::remove(full_path.c_str()) == 0;
#endif
}

} // namespace w32b
