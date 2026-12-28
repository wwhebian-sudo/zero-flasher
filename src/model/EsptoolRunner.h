#pragma once

#include <string>
#include <vector>

namespace zeroflasher {

class EsptoolRunner {
public:
    static std::vector<std::string> BuildChipIdArgs(
        const std::string& port,
        const std::string& esptoolBin = "esptool",
        bool noStub = false
    );

    static std::vector<std::string> BuildWriteFlashArgs(
        const std::string& port,
        const std::string& binPath,
        const std::string& offset = "0x0",
        int baud = 460800,
        const std::string& esptoolBin = "esptool",
        bool noStub = false
    );

    static std::vector<std::string> BuildEraseFlashArgs(
        const std::string& port,
        const std::string& esptoolBin = "esptool",
        bool noStub = false
    );

    // Parses "(42 %)" style progress from esptool stdout. Returns -1 if no percentage found.
    static int ParseProgressPercent(const std::string& line);

    // Parses "Detecting chip type... ESP32-S3" or "Chip is ESP32-S3 (revision ...)"
    static std::string ParseChipName(const std::string& output);
};

} // namespace zeroflasher
