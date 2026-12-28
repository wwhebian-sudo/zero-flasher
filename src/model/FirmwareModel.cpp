#include "model/FirmwareModel.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace zeroflasher {
namespace fs = std::filesystem;

namespace {
std::string NormalizeChip(std::string s) {
    std::string out;
    for (char c : s) {
        if (c == '-' || c == '_' || c == ' ') continue;
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}
} // namespace

std::vector<FirmwareEntry> FirmwareModel::ScanLocalBinFiles(const std::vector<std::string>& searchDirs) {
    std::vector<FirmwareEntry> list;
    std::unordered_set<std::string> seen;

    for (const auto& dirStr : searchDirs) {
        std::error_code ec;
        fs::path root(dirStr);
        if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) {
            continue;
        }
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec);
        fs::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            if (it.depth() > 3) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            if (it->path().extension() != ".bin") continue;
            std::string full = it->path().string();
            if (!seen.insert(full).second) continue;

            FirmwareEntry entry;
            entry.id = full;
            entry.name = it->path().filename().string();
            entry.device = "Local";
            entry.localPath = full;
            entry.sizeBytes = it->file_size(ec);
            list.push_back(std::move(entry));
        }
    }

    std::sort(list.begin(), list.end(), [](const FirmwareEntry& a, const FirmwareEntry& b) {
        return a.name < b.name;
    });
    return list;
}

std::string FirmwareModel::FormatSize(uint64_t bytes) {
    std::ostringstream oss;
    if (bytes < 1024) {
        oss << bytes << " B";
    } else if (bytes < 1024ULL * 1024ULL) {
        oss << std::fixed << std::setprecision(1) << (static_cast<double>(bytes) / 1024.0) << " KB";
    } else {
        oss << std::fixed << std::setprecision(2) << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MB";
    }
    return oss.str();
}

bool FirmwareModel::IsChipCompatible(const std::string& expectedChip, const std::string& detectedChip) {
    if (expectedChip.empty() || detectedChip.empty()) {
        return true; // Unknown/generic local .bin allowed with warning
    }
    const std::string exp = NormalizeChip(expectedChip);
    const std::string det = NormalizeChip(detectedChip);
    return det.find(exp) != std::string::npos || exp == det;
}

} // namespace zeroflasher
