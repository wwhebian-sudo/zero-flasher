#include "model/SerialPortModel.h"

#include <algorithm>
#include <filesystem>

namespace zeroflasher {
namespace fs = std::filesystem;

bool SerialPortModel::IsEspSerialPortName(const std::string& fileName) {
    return fileName.rfind("ttyACM", 0) == 0 ||
           fileName.rfind("ttyUSB", 0) == 0;
}

std::vector<SerialPortInfo> SerialPortModel::ScanPorts(const std::string& devDir) {
    std::vector<SerialPortInfo> ports;
    std::error_code ec;
    if (!fs::exists(devDir, ec) || !fs::is_directory(devDir, ec)) {
        return ports;
    }

    for (const auto& entry : fs::directory_iterator(devDir, fs::directory_options::skip_permission_denied, ec)) {
        std::string name = entry.path().filename().string();
        if (IsEspSerialPortName(name)) {
            SerialPortInfo info;
            info.devicePath = entry.path().string();
            info.displayName = name;
            ports.push_back(std::move(info));
        }
    }

    std::sort(ports.begin(), ports.end(), [](const SerialPortInfo& a, const SerialPortInfo& b) {
        return a.devicePath < b.devicePath;
    });
    return ports;
}

} // namespace zeroflasher
