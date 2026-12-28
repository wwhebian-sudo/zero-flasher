#pragma once

#include <string>
#include <vector>

namespace zeroflasher {

struct SerialPortInfo {
    std::string devicePath; // e.g. /dev/ttyACM0
    std::string displayName;
};

class SerialPortModel {
public:
    static std::vector<SerialPortInfo> ScanPorts(const std::string& devDir = "/dev");
    static bool IsEspSerialPortName(const std::string& fileName);
};

} // namespace zeroflasher
