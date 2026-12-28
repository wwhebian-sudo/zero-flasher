#include "model/EsptoolRunner.h"

#include <cctype>
#include <sstream>

namespace zeroflasher {

std::vector<std::string> EsptoolRunner::BuildChipIdArgs(
    const std::string& port,
    const std::string& esptoolBin,
    bool noStub
) {
    std::vector<std::string> args = {esptoolBin};
    if (noStub) args.push_back("--no-stub");
    args.insert(args.end(), {"--port", port, "chip_id"});
    return args;
}

std::vector<std::string> EsptoolRunner::BuildWriteFlashArgs(
    const std::string& port,
    const std::string& binPath,
    const std::string& offset,
    int baud,
    const std::string& esptoolBin,
    bool noStub
) {
    std::vector<std::string> args = {esptoolBin};
    if (noStub) args.push_back("--no-stub");
    args.insert(args.end(), {"--port", port, "--baud", std::to_string(baud), "write_flash"});
    // Note: ROM bootloader (--no-stub) does not support compressed flash writes (-z).
    if (!noStub) args.push_back("-z");
    args.insert(args.end(), {offset, binPath});
    return args;
}

std::vector<std::string> EsptoolRunner::BuildEraseFlashArgs(
    const std::string& port,
    const std::string& esptoolBin,
    bool noStub
) {
    std::vector<std::string> args = {esptoolBin};
    if (noStub) args.push_back("--no-stub");
    args.insert(args.end(), {"--port", port, "erase_flash"});
    return args;
}

int EsptoolRunner::ParseProgressPercent(const std::string& line) {
    size_t open = line.rfind('(');
    size_t pct = line.rfind('%');
    if (open == std::string::npos || pct == std::string::npos || pct <= open + 1) {
        return -1;
    }
    std::string numStr;
    for (size_t i = open + 1; i < pct; ++i) {
        char c = line[i];
        if (std::isdigit(static_cast<unsigned char>(c))) {
            numStr.push_back(c);
        } else if (!std::isspace(static_cast<unsigned char>(c))) {
            return -1;
        }
    }
    if (numStr.empty()) return -1;
    try {
        int val = std::stoi(numStr);
        return (val >= 0 && val <= 100) ? val : -1;
    } catch (...) {
        return -1;
    }
}

std::string EsptoolRunner::ParseChipName(const std::string& output) {
    std::istringstream iss(output);
    std::string line;
    while (std::getline(iss, line)) {
        const std::string key1 = "Chip is ";
        size_t p = line.find(key1);
        if (p != std::string::npos) {
            std::string rest = line.substr(p + key1.size());
            size_t sp = rest.find(' ');
            return (sp == std::string::npos) ? rest : rest.substr(0, sp);
        }
        const std::string key2 = "Detecting chip type... ";
        p = line.find(key2);
        if (p != std::string::npos) {
            std::string rest = line.substr(p + key2.size());
            while (!rest.empty() && (rest.back() == '\r' || rest.back() == '\n' || rest.back() == ' ')) {
                rest.pop_back();
            }
            if (!rest.empty()) return rest;
        }
    }
    return "";
}

} // namespace zeroflasher
