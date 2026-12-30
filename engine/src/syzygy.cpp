#include "waterfish/syzygy.h"

#include <filesystem>

namespace waterfish::syzygy {

bool Tablebases::init(const std::string& path, std::string* message) {
    clear();
    if (path.empty() || path == "<empty>") {
        if (message) *message = "Syzygy path cleared";
        return true;
    }

    std::error_code ec;
    std::filesystem::path p(path);
    if (!std::filesystem::exists(p, ec) || !std::filesystem::is_directory(p, ec)) {
        if (message) *message = "Syzygy directory does not exist: " + path;
        return false;
    }

    int count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(p, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto ext = entry.path().extension().string();
        if (ext == ".rtbw" || ext == ".rtbz") {
            ++count;
        }
    }

    path_ = path;
    detected_files_ = count;
    // Note: actual WDL/DTZ probing requires linking a Syzygy backend (e.g. Fathom).
    // Report honestly so users never assume tablebases are actively probed when absent.
    available_ = false;
    max_cardinality_ = 0;
    if (message) {
        if (count > 0) {
            *message = "Found " + std::to_string(count) +
                       " Syzygy file(s) in " + path +
                       "; probing backend not linked in this build (falling back gracefully)";
        } else {
            *message = "No .rtbw/.rtbz tablebase files found in " + path;
        }
    }
    return true;
}

void Tablebases::clear() {
    available_ = false;
    max_cardinality_ = 0;
    detected_files_ = 0;
    path_.clear();
}

ProbeResult Tablebases::probe_wdl(const Position&) const {
    return ProbeResult::UNAVAILABLE;
}

}  // namespace waterfish::syzygy
