#pragma once

#include "model/FirmwareModel.h"

#include <string>
#include <vector>

namespace zeroflasher {

class CatalogJson {
public:
    static std::vector<FirmwareEntry> Parse(const std::string& jsonText);
    static std::vector<FirmwareEntry> LoadFile(const std::string& filePath);
};

} // namespace zeroflasher
