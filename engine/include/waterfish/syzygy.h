#pragma once

#include <string>
#include "waterfish/position.h"
#include "waterfish/types.h"

namespace waterfish::syzygy {

enum class ProbeResult {
    UNAVAILABLE,
    LOSS,
    BLESSED_LOSS,
    DRAW,
    CURSED_WIN,
    WIN
};

// Optional Syzygy tablebase interface.
// Gracefully degrades when no path is configured or no TB probing backend is linked.
class Tablebases {
public:
    bool init(const std::string& path, std::string* message = nullptr);
    void clear();

    bool is_available() const { return available_; }
    int max_cardinality() const { return max_cardinality_; }
    const std::string& path() const { return path_; }
    int detected_file_count() const { return detected_files_; }

    // Probing returns UNAVAILABLE unless a full Syzygy backend (e.g. Fathom) is linked.
    ProbeResult probe_wdl(const Position& pos) const;

private:
    bool available_ = false;
    int max_cardinality_ = 0;
    int detected_files_ = 0;
    std::string path_;
};

}  // namespace waterfish::syzygy
