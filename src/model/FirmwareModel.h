#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace zeroflasher {

struct FirmwareEntry {
    std::string id;
    std::string name;
    std::string device;      // e.g. Cardputer-Adv, StackChan, CoreS3
    std::string chip;        // e.g. ESP32-S3, ESP32, ESP32-C3 (empty = unknown/any)
    std::string version;
    std::string offset = "0x0";
    int baud = 460800;
    uint64_t sizeBytes = 0;
    std::string url;         // Online download URL (empty for local-only .bin)
    std::string localPath;   // Local cached or TF-card path
    std::string sha256;      // Optional integrity hash
    int downloads = 0;       // Download count from M5Burner catalog
    bool isLocalOnly() const { return url.empty(); }
};

class FirmwareModel {
public:
    static std::vector<FirmwareEntry> ScanLocalBinFiles(const std::vector<std::string>& searchDirs);
    static std::string FormatSize(uint64_t bytes);
    static bool IsChipCompatible(const std::string& expectedChip, const std::string& detectedChip);
};

} // namespace zeroflasher
