#include "model/CatalogJson.h"

#include <cctype>
#include <fstream>
#include <sstream>

namespace zeroflasher {
namespace {

std::string ExtractStringField(const std::string& obj, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    size_t pos = obj.find(pattern);
    if (pos == std::string::npos) return "";
    pos = obj.find(':', pos + pattern.size());
    if (pos == std::string::npos) return "";
    pos = obj.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    ++pos;
    std::string out;
    while (pos < obj.size()) {
        char c = obj[pos++];
        if (c == '\\' && pos < obj.size()) {
            out.push_back(obj[pos++]);
            continue;
        }
        if (c == '"') break;
        out.push_back(c);
    }
    return out;
}

int ExtractIntField(const std::string& obj, const std::string& key, int fallback) {
    const std::string pattern = "\"" + key + "\"";
    size_t pos = obj.find(pattern);
    if (pos == std::string::npos) return fallback;
    pos = obj.find(':', pos + pattern.size());
    if (pos == std::string::npos) return fallback;
    ++pos;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    std::string num;
    while (pos < obj.size() && std::isdigit(static_cast<unsigned char>(obj[pos]))) {
        num.push_back(obj[pos++]);
    }
    if (num.empty()) return fallback;
    try { return std::stoi(num); } catch (...) { return fallback; }
}

} // namespace

std::vector<FirmwareEntry> CatalogJson::Parse(const std::string& jsonText) {
    std::vector<FirmwareEntry> list;
    size_t arrStart = jsonText.find("\"firmwares\"");
    if (arrStart == std::string::npos) return list;
    arrStart = jsonText.find('[', arrStart);
    if (arrStart == std::string::npos) return list;

    size_t pos = arrStart + 1;
    while (pos < jsonText.size()) {
        size_t objStart = jsonText.find('{', pos);
        if (objStart == std::string::npos) break;
        int depth = 0;
        size_t objEnd = objStart;
        bool inStr = false;
        while (objEnd < jsonText.size()) {
            char c = jsonText[objEnd];
            if (c == '"' && (objEnd == 0 || jsonText[objEnd - 1] != '\\')) inStr = !inStr;
            if (!inStr) {
                if (c == '{') ++depth;
                else if (c == '}') {
                    --depth;
                    if (depth == 0) break;
                }
            }
            ++objEnd;
        }
        if (depth != 0) break;

        std::string obj = jsonText.substr(objStart, objEnd - objStart + 1);
        FirmwareEntry e;
        e.id = ExtractStringField(obj, "id");
        e.name = ExtractStringField(obj, "name");
        e.device = ExtractStringField(obj, "device");
        e.chip = ExtractStringField(obj, "chip");
        e.version = ExtractStringField(obj, "version");
        std::string off = ExtractStringField(obj, "offset");
        e.offset = off.empty() ? "0x0" : off;
        e.baud = ExtractIntField(obj, "baud", 460800);
        e.downloads = ExtractIntField(obj, "downloads", 0);
        e.url = ExtractStringField(obj, "url");
        e.sha256 = ExtractStringField(obj, "sha256");

        if (!e.name.empty()) {
            list.push_back(std::move(e));
        }
        pos = objEnd + 1;
        size_t nextArrClose = jsonText.find(']', pos);
        size_t nextObj = jsonText.find('{', pos);
        if (nextArrClose != std::string::npos && (nextObj == std::string::npos || nextArrClose < nextObj)) {
            break;
        }
    }
    return list;
}

std::vector<FirmwareEntry> CatalogJson::LoadFile(const std::string& filePath) {
    std::ifstream ifs(filePath);
    if (!ifs.is_open()) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return Parse(oss.str());
}

} // namespace zeroflasher
