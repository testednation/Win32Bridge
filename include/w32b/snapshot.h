#pragma once

#include "w32b/profile.h"

#include <string>
#include <vector>

namespace w32b {

struct SnapshotMeta {
    std::string filename;
    std::string timestamp; // YYYY-MM-DD HH:MM:SS
    std::string label;     // Human-readable reason (e.g. "Before Win11 Fixes")
    std::string full_path;
};

// Sanitize a human label and build a sortable filename:
//   YYYYMMDD_HHMMSS_<sanitized-label>.w32b
std::string make_snapshot_filename(const std::string& label, const std::string& ts_override = "");

// Parse timestamp & readable label back out of a snapshot filename.
bool parse_snapshot_filename(const std::string& filename, std::string& out_timestamp, std::string& out_label);

// Ensure snapshots_dir exists and save a .w32b snapshot bundle there.
bool save_snapshot_bundle(const std::string& snapshots_dir,
                          const std::string& label,
                          const PortableProfile& prof,
                          std::string* out_full_path = nullptr,
                          const std::string& ts_override = "");

// List all .w32b snapshots in snapshots_dir, sorted newest-first.
std::vector<SnapshotMeta> list_snapshot_bundles(const std::string& snapshots_dir);

// Delete a snapshot file cleanly.
bool delete_snapshot_bundle(const std::string& full_path);

} // namespace w32b
