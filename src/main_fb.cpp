#include "model/CatalogJson.h"
#include "model/EsptoolRunner.h"
#include "model/FirmwareModel.h"
#include "model/I18n.h"
#include "model/SerialPortModel.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <linux/fb.h>
#include <linux/input.h>
#include <mutex>
#include <poll.h>
#include <string>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {

using namespace zeroflasher;

constexpr int kW = 320;
constexpr int kH = 170;
constexpr int kTopH = 22;
constexpr int kHintH = 22;
constexpr int kRowH = 30;
constexpr int kVisibleRows = 4;

constexpr uint32_t kBg = 0x101318;
constexpr uint32_t kBar = 0x1A1F28;
constexpr uint32_t kFocus = 0x243447;
constexpr uint32_t kAccent = 0xFBBF24;
constexpr uint32_t kText = 0xF0F4F8;
constexpr uint32_t kSub = 0x9AA5B4;
constexpr uint32_t kOk = 0x4CAF50;
constexpr uint32_t kWarn = 0xFFB74D;
constexpr uint32_t kDanger = 0xEF5350;

std::atomic<bool> g_running{true};
std::atomic<bool> g_dirty{true};
std::atomic<pid_t> g_childPid{-1};
void OnSig(int) { g_running = false; }

inline uint16_t To565(uint32_t rgb) {
    return static_cast<uint16_t>((((rgb >> 16) & 0xF8) << 8) | (((rgb >> 8) & 0xFC) << 3) | ((rgb & 0xF8) >> 3));
}

inline uint32_t Blend(uint32_t bg, uint32_t fg, uint8_t a) {
    uint32_t inv = 255 - a;
    uint32_t r = (((bg >> 16) & 0xFF) * inv + ((fg >> 16) & 0xFF) * a) / 255;
    uint32_t g = (((bg >> 8) & 0xFF) * inv + ((fg >> 8) & 0xFF) * a) / 255;
    uint32_t b = ((bg & 0xFF) * inv + (fg & 0xFF) * a) / 255;
    return (r << 16) | (g << 8) | b;
}

bool DecodeUtf8(const std::string& s, size_t& i, uint32_t& cp) {
    if (i >= s.size()) return false;
    uint8_t c = static_cast<uint8_t>(s[i]);
    if (c < 0x80) { cp = c; ++i; return true; }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
        cp = ((c & 0x1F) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3F); i += 2; return true;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
        cp = ((c & 0x0F) << 12) | ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 6) | (static_cast<uint8_t>(s[i + 2]) & 0x3F);
        i += 3; return true;
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
        cp = ((c & 0x07) << 18) | ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 12) |
             ((static_cast<uint8_t>(s[i + 2]) & 0x3F) << 6) | (static_cast<uint8_t>(s[i + 3]) & 0x3F);
        i += 4; return true;
    }
    cp = '?'; ++i; return true;
}

class Fb {
public:
    ~Fb() { Close(); }
    bool Open() {
        fd_ = open("/dev/fb_lcd", O_RDWR);
        if (fd_ < 0) fd_ = open("/dev/fb0", O_RDWR);
        if (fd_ < 0) return false;
        if (ioctl(fd_, FBIOGET_FSCREENINFO, &fi_) != 0 || ioctl(fd_, FBIOGET_VSCREENINFO, &vi_) != 0) {
            Close(); return false;
        }
        w_ = static_cast<int>(vi_.xres);
        h_ = static_cast<int>(vi_.yres);
        mem_ = static_cast<uint8_t*>(mmap(nullptr, fi_.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0));
        if (mem_ == MAP_FAILED) { mem_ = nullptr; Close(); return false; }
        buf_.assign(static_cast<size_t>(w_ * h_), kBg);
        return true;
    }
    void Close() {
        if (mem_) { munmap(mem_, fi_.smem_len); mem_ = nullptr; }
        if (fd_ >= 0) { close(fd_); fd_ = -1; }
    }
    bool LoadFont(int px) {
        if (FT_Init_FreeType(&ft_) != 0) return false;
        const char* paths[] = {
            "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
            "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            nullptr
        };
        for (int i = 0; paths[i]; ++i) {
            if (access(paths[i], R_OK) == 0 && FT_New_Face(ft_, paths[i], 0, &face_) == 0) {
                FT_Set_Pixel_Sizes(face_, 0, static_cast<FT_UInt>(px));
                return true;
            }
        }
        return false;
    }
    void Clear(uint32_t c) { std::fill(buf_.begin(), buf_.end(), c); }
    void FillRect(int x, int y, int w, int h, uint32_t c) {
        for (int yy = y; yy < y + h; ++yy) {
            if (yy < 0 || yy >= h_) continue;
            for (int xx = x; xx < x + w; ++xx) {
                if (xx < 0 || xx >= w_) continue;
                buf_[static_cast<size_t>(yy * w_ + xx)] = c;
            }
        }
    }
    void Border(int x, int y, int w, int h, uint32_t c) {
        FillRect(x, y, w, 1, c); FillRect(x, y + h - 1, w, 1, c);
        FillRect(x, y, 1, h, c); FillRect(x + w - 1, y, 1, h, c);
    }
    int Measure(const std::string& t) {
        if (!face_) return 0;
        int w = 0; size_t i = 0; uint32_t cp = 0;
        while (DecodeUtf8(t, i, cp)) {
            if (FT_Load_Char(face_, cp, FT_LOAD_DEFAULT) == 0) w += static_cast<int>(face_->glyph->advance.x >> 6);
        }
        return w;
    }
    void Text(int x, int by, const std::string& t, uint32_t c, int maxW = 0) {
        if (!face_) return;
        int px = x; int lim = maxW > 0 ? x + maxW : w_; size_t i = 0; uint32_t cp = 0;
        while (DecodeUtf8(t, i, cp)) {
            if (FT_Load_Char(face_, cp, FT_LOAD_RENDER) != 0) continue;
            auto g = face_->glyph;
            int adv = static_cast<int>(g->advance.x >> 6);
            if (px + adv > lim) break;
            for (unsigned r = 0; r < g->bitmap.rows; ++r) {
                for (unsigned col = 0; col < g->bitmap.width; ++col) {
                    uint8_t a = g->bitmap.buffer[r * g->bitmap.pitch + col];
                    if (!a) continue;
                    int dx = px + g->bitmap_left + static_cast<int>(col);
                    int dy = by - g->bitmap_top + static_cast<int>(r);
                    if (dx >= 0 && dy >= 0 && dx < w_ && dy < h_) {
                        uint32_t& dst = buf_[static_cast<size_t>(dy * w_ + dx)];
                        dst = Blend(dst, c, a);
                    }
                }
            }
            px += adv;
        }
    }
    void TextRight(int rx, int by, const std::string& t, uint32_t c) { Text(rx - Measure(t), by, t, c); }
    void Present() {
        if (!mem_) return;
        for (int y = 0; y < h_; ++y) {
            uint16_t* row = reinterpret_cast<uint16_t*>(mem_ + y * fi_.line_length);
            const uint32_t* src = &buf_[static_cast<size_t>(y * w_)];
            for (int x = 0; x < w_; ++x) row[x] = To565(src[x]);
        }
    }
private:
    int fd_ = -1, w_ = kW, h_ = kH;
    fb_fix_screeninfo fi_{}; fb_var_screeninfo vi_{};
    uint8_t* mem_ = nullptr;
    std::vector<uint32_t> buf_;
    FT_Library ft_ = nullptr; FT_Face face_ = nullptr;
};

void DrawRow(Fb& fb, int slot, const std::string& left, const std::string& right, bool sel, uint32_t rc = kSub) {
    int y = kTopH + 2 + slot * (kRowH + 1);
    fb.FillRect(2, y, kW - 4, kRowH, sel ? kFocus : kBg);
    if (sel) fb.Border(2, y, kW - 4, kRowH, kAccent);
    int rw = right.empty() ? 0 : fb.Measure(right) + 12;
    fb.Text(8, y + 20, (sel ? "> " : "  ") + left, kText, kW - 20 - rw);
    if (!right.empty()) fb.TextRight(kW - 10, y + 20, right, rc);
}

struct TaskState {
    bool running = false;
    bool finished = false;
    bool success = false;
    int progress = 0;
    std::string title;
    std::string statusLine;
};

int RunCommandStream(const std::vector<std::string>& args, std::function<void(const std::string&)> onLine) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return -1; }
    if (pid == 0) {
        setenv("PYTHONUNBUFFERED", "1", 1);
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    close(pfd[1]);
    g_childPid = pid;
    char buf[256];
    std::string pending;
    while (true) {
        ssize_t n = read(pfd[0], buf, sizeof(buf));
        if (n > 0) {
            pending.append(buf, static_cast<size_t>(n));
            size_t pos;
            while ((pos = pending.find_first_of("\r\n")) != std::string::npos) {
                std::string line = pending.substr(0, pos);
                pending.erase(0, pos + 1);
                if (!line.empty()) onLine(line);
            }
        } else if (n == 0) {
            break;
        }
    }
    if (!pending.empty()) onLine(pending);
    close(pfd[0]);
    g_childPid = -1;
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

std::string CachedCatalogPath() {
    if (const char* home = std::getenv("HOME")) {
        return std::string(home) + "/.cache/zero-flasher/firmwares.json";
    }
    return "/tmp/zero-flasher-firmwares.json";
}

constexpr const char* kOnlineCatalogUrl =
    "https://raw.githubusercontent.com/wwhebian-sudo/zero-flasher/main/assets/firmwares.json";

struct EsptoolChoice {
    std::string bin;
    bool noStub = false;
    int baud = 460800;
};

EsptoolChoice SelectEsptool(bool forceNoStub) {
    std::string bin = "esptool";
    if (access("/usr/bin/esptool", X_OK) == 0) bin = "/usr/bin/esptool";
    else if (access("/usr/bin/esptool.py", X_OK) == 0) bin = "/usr/bin/esptool.py";
    // Auto-fallback to --no-stub if Debian 13 stripped stub_flasher_*.json blobs.
    bool hasStub = access("/usr/lib/python3/dist-packages/esptool/targets/stub_flasher/stub_flasher_32s3.json", R_OK) == 0;
    bool useNoStub = forceNoStub || !hasStub;
    return {bin, useNoStub, useNoStub ? 460800 : 115200};
}

char KeyCodeToChar(uint16_t code) {
    static const char* kTop = "qwertyuiop";
    if (code >= KEY_Q && code <= KEY_P) return kTop[code - KEY_Q];
    static const char* kHome = "asdfghjkl";
    if (code >= KEY_A && code <= KEY_L) return kHome[code - KEY_A];
    static const char* kBot = "zxcvbnm";
    if (code >= KEY_Z && code <= KEY_M) return kBot[code - KEY_Z];
    if (code >= KEY_1 && code <= KEY_9) return static_cast<char>('1' + (code - KEY_1));
    if (code == KEY_0) return '0';
    if (code == KEY_MINUS) return '-';
    if (code == KEY_SPACE) return ' ';
    return 0;
}

std::string ToLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

enum class Screen { Home, OnlineCats, Online, Local, Detect, Tools };
enum class Modal { None, ConfirmFlash, ConfirmErase, Progress, Result };

std::vector<std::string> DefaultFirmwareDirs() {
    std::vector<std::string> dirs;
    if (const char* home = std::getenv("HOME")) {
        dirs.push_back(std::string(home) + "/firmwares");
        dirs.push_back(std::string(home) + "/Downloads");
    }
    dirs.push_back("/media");
    dirs.push_back("/mnt");
    return dirs;
}

} // namespace

int main() {
    std::signal(SIGINT, OnSig);
    std::signal(SIGTERM, OnSig);

    Fb fb;
    if (!fb.Open()) {
        std::cerr << "Failed to open framebuffer" << std::endl;
        return 1;
    }
    fb.LoadFont(13);

    int kbd = open("/dev/input/cardputer-zero-internal", O_RDONLY | O_NONBLOCK);
    if (kbd < 0) kbd = open("/dev/input/event3", O_RDONLY | O_NONBLOCK);
    bool grabbed = (kbd >= 0 && ioctl(kbd, EVIOCGRAB, 1) == 0);

    Screen screen = Screen::Home;
    Modal modal = Modal::None;
    int cursor = 0;
    int modalCursor = 0; // 0 = Cancel, 1 = Confirm
    std::vector<SerialPortInfo> ports;
    std::vector<FirmwareEntry> localBins;
    std::vector<FirmwareEntry> catalog;
    std::vector<std::pair<std::string, int>> categories;
    auto reloadCatalog = [&]() {
        const std::string cached = CachedCatalogPath();
        catalog = CatalogJson::LoadFile(cached);
        if (catalog.empty()) {
            catalog = CatalogJson::LoadFile("/usr/share/zero-flasher/firmwares.json");
        }
        categories.clear();
        for (const auto& f : catalog) {
            bool found = false;
            for (auto& c : categories) {
                if (c.first == f.device) { ++c.second; found = true; break; }
            }
            if (!found) categories.push_back({f.device, 1});
        }
        std::sort(categories.begin(), categories.end(),
                  [](const auto& a, const auto& b) { return a.second > b.second; });
    };
    reloadCatalog();
    bool forceNoStub = false; // Default: FAST stub + zlib (-z) @ 115200 (PC-speed on USB-CDC!)
    std::vector<FirmwareEntry> filteredCatalog;
    std::string selectedCategory = "All";
    bool searchActive = false;
    std::string searchQuery;
    auto applyCatalogFilter = [&](const std::string& cat) {
        selectedCategory = cat;
        filteredCatalog.clear();
        const std::string needle = ToLowerStr(searchQuery);
        for (const auto& f : catalog) {
            if (cat != "All" && f.device != cat) continue;
            if (!needle.empty() && ToLowerStr(f.name).find(needle) == std::string::npos) continue;
            filteredCatalog.push_back(f);
        }
        std::sort(filteredCatalog.begin(), filteredCatalog.end(),
                  [](const FirmwareEntry& a, const FirmwareEntry& b) {
                      return a.downloads > b.downloads;
                  });
    };
    FirmwareEntry pendingBin;
    std::string pendingPort;
    std::string pendingOffset = "0x0";
    std::mutex taskMtx;
    TaskState task;
    int animTick = 0;
    int idleTicks = 0;

    auto startEsptoolTask = [&](const std::string& title, const std::vector<std::string>& args) {
        {
            std::lock_guard<std::mutex> lock(taskMtx);
            task = TaskState{};
            task.running = true;
            task.title = title;
            task.progress = 5;
            task.statusLine = "Connecting...";
        }
        modal = Modal::Progress;
        g_dirty = true;
        std::thread([&, args]() {
            int rc = RunCommandStream(args, [&](const std::string& line) {
                std::lock_guard<std::mutex> lock(taskMtx);
                int pct = EsptoolRunner::ParseProgressPercent(line);
                if (pct < 0) {
                    // Parse curl --progress-bar output like "### 42.5%"
                    size_t pc = line.rfind('%');
                    if (pc != std::string::npos && pc > 0) {
                        size_t s = pc;
                        while (s > 0 && (std::isdigit(static_cast<unsigned char>(line[s - 1])) || line[s - 1] == '.')) --s;
                        if (s < pc) {
                            try {
                                int v = static_cast<int>(std::stod(line.substr(s, pc - s)));
                                if (v >= 0 && v <= 100) pct = v;
                            } catch (...) {}
                        }
                    }
                }
                if (pct >= 0) task.progress = pct;
                task.statusLine = line;
                g_dirty = true;
            });
            std::lock_guard<std::mutex> lock(taskMtx);
            task.running = false;
            task.finished = true;
            task.success = (rc == 0);
            if (rc == 0) task.progress = 100;
            task.statusLine = (rc == 0)
                ? I18n::Tr(StrKey::FlashSuccess)
                : I18n::Tr(StrKey::FlashFailed);
            modal = Modal::Result;
            g_dirty = true;
        }).detach();
    };

    while (g_running) {
        if (g_dirty.exchange(false)) {
            fb.Clear(kBg);
            fb.FillRect(0, 0, kW, kTopH, kBar);
            const bool zh = (I18n::GetLanguage() == Language::ZH);
            fb.Text(6, 16, I18n::Tr(StrKey::AppTitle), kText);
            fb.TextRight(kW - 6, 16, (screen == Screen::Online && searchActive) ? ("/" + searchQuery + "_") : "v1.7.0", kSub);

            if (screen == Screen::Home) {
                DrawRow(fb, 0, I18n::Tr(StrKey::MenuOnline), I18n::Tr(StrKey::MenuOnlineDesc), cursor == 0);
                DrawRow(fb, 1, I18n::Tr(StrKey::MenuLocal), I18n::Tr(StrKey::MenuLocalDesc), cursor == 1);
                DrawRow(fb, 2, I18n::Tr(StrKey::MenuDetect), I18n::Tr(StrKey::MenuDetectDesc), cursor == 2);
                DrawRow(fb, 3, I18n::Tr(StrKey::MenuTools), I18n::Tr(StrKey::MenuToolsDesc), cursor == 3);
            } else if (screen == Screen::Local) {
                if (localBins.empty()) {
                    DrawRow(fb, 0, zh ? "未找到 .bin 固件文件" : "No .bin files found", "", false, kWarn);
                    DrawRow(fb, 1, zh ? "放入 ~/firmwares/ 或 TF 卡" : "Place in ~/firmwares/ or TF", "", false, kSub);
                } else {
                    int start = cursor >= kVisibleRows ? cursor - kVisibleRows + 1 : 0;
                    for (int s = 0; s < kVisibleRows && start + s < static_cast<int>(localBins.size()); ++s) {
                        const auto& f = localBins[static_cast<size_t>(start + s)];
                        DrawRow(fb, s, f.name, FirmwareModel::FormatSize(f.sizeBytes), (start + s) == cursor, kAccent);
                    }
                }
            } else if (screen == Screen::OnlineCats) {
                int totalCats = static_cast<int>(categories.size());
                int start = cursor >= kVisibleRows ? cursor - kVisibleRows + 1 : 0;
                for (int s = 0; s < kVisibleRows && start + s < totalCats; ++s) {
                    const auto& c = categories[static_cast<size_t>(start + s)];
                    DrawRow(fb, s, c.first, std::to_string(c.second), (start + s) == cursor, kAccent);
                }
            } else if (screen == Screen::Online) {
                if (filteredCatalog.empty()) {
                    DrawRow(fb, 0, zh ? "该分类暂无固件" : "No firmwares here", "", false, kWarn);
                } else {
                    int start = cursor >= kVisibleRows ? cursor - kVisibleRows + 1 : 0;
                    for (int s = 0; s < kVisibleRows && start + s < static_cast<int>(filteredCatalog.size()); ++s) {
                        const auto& f = filteredCatalog[static_cast<size_t>(start + s)];
                        std::string cachedPath;
                        if (const char* home = std::getenv("HOME")) {
                            cachedPath = std::string(home) + "/firmwares/" + f.id + ".bin";
                        }
                        bool cached = (!cachedPath.empty() && access(cachedPath.c_str(), R_OK) == 0);
                        std::string dlBadge;
                        if (cached) {
                            dlBadge = "[CACHED]";
                        } else if (f.downloads >= 1000) {
                            dlBadge = std::to_string(f.downloads / 1000) + "k";
                        } else {
                            dlBadge = std::to_string(f.downloads);
                        }
                        DrawRow(fb, s, f.name, dlBadge, (start + s) == cursor, cached ? kOk : kAccent);
                    }
                }
            } else if (screen == Screen::Detect) {
                if (ports.empty()) {
                    DrawRow(fb, 0, I18n::Tr(StrKey::NoPortFound), "", false, kWarn);
                    DrawRow(fb, 1, I18n::Tr(StrKey::PowerWarning), "", false, kSub);
                } else {
                    for (int s = 0; s < kVisibleRows && s < static_cast<int>(ports.size()); ++s) {
                        DrawRow(fb, s, ports[static_cast<size_t>(s)].devicePath, "USB", s == cursor, kOk);
                    }
                }
            } else if (screen == Screen::Tools) {
                DrawRow(fb, 0, zh ? "擦除整片 Flash (救砖)" : "Erase Flash (Rescue)", "esptool", cursor == 0, kDanger);
                DrawRow(fb, 1, zh ? "偏移切换: " + pendingOffset : "Offset: " + pendingOffset, "Enter", cursor == 1, kAccent);
                DrawRow(fb, 2, zh ? (forceNoStub ? "模式: 兼容 ROM (无压缩)" : "模式: 极速 Stub (推荐)") : (forceNoStub ? "Mode: ROM (Compat)" : "Mode: Stub (Fast)"), "Enter", cursor == 2, forceNoStub ? kWarn : kOk);
                DrawRow(fb, 3, I18n::Tr(StrKey::PowerWarning), "", false, kWarn);
            }

            if (modal != Modal::None) {
                int mw = kW - 28, mh = 112, mx = (kW - mw) / 2, my = (kH - mh) / 2;
                fb.FillRect(mx, my, mw, mh, kBar);
                fb.Border(mx, my, mw, mh, kAccent);
                if (modal == Modal::ConfirmFlash || modal == Modal::ConfirmErase) {
                    std::string title = (modal == Modal::ConfirmFlash)
                        ? (zh ? "确认刷入固件" : "Confirm Flash")
                        : (zh ? "确认擦除 Flash" : "Confirm Erase");
                    std::string line1 = (modal == Modal::ConfirmFlash)
                        ? (pendingBin.name + " @ " + pendingOffset)
                        : pendingPort;
                    std::string line2 = (pendingPort.empty() ? I18n::Tr(StrKey::NoPortFound) : pendingPort);
                    fb.Text(mx + 10, my + 24, title, kWarn, mw - 20);
                    fb.Text(mx + 10, my + 46, line1, kText, mw - 20);
                    fb.Text(mx + 10, my + 66, line2, pendingPort.empty() ? kDanger : kOk, mw - 20);
                    int by = my + 78;
                    fb.FillRect(mx + 20, by, 96, 22, modalCursor == 0 ? kFocus : kBg);
                    if (modalCursor == 0) fb.Border(mx + 20, by, 96, 22, kAccent);
                    fb.Text(mx + 44, by + 16, zh ? "取消" : "Cancel", kText);
                    fb.FillRect(mx + mw - 116, by, 96, 22, modalCursor == 1 ? kDanger : kBg);
                    if (modalCursor == 1) fb.Border(mx + mw - 116, by, 96, 22, kText);
                    fb.Text(mx + mw - 90, by + 16, zh ? "开始" : "Start", kText);
                } else {
                    std::lock_guard<std::mutex> lock(taskMtx);
                    static const char* kDots[] = {"", ".", "..", "..."};
                    std::string title = task.title + (task.running ? kDots[animTick % 4] : "");
                    fb.Text(mx + 10, my + 24, title, task.finished ? (task.success ? kOk : kDanger) : kAccent, mw - 20);
                    int bw = mw - 20;
                    fb.FillRect(mx + 10, my + 38, bw, 12, kBg);
                    fb.FillRect(mx + 10, my + 38, (bw * task.progress) / 100, 12, task.finished && !task.success ? kDanger : kAccent);
                    if (task.running && bw > 36) {
                        int sx = (animTick * 16) % (bw - 26);
                        fb.FillRect(mx + 10 + sx, my + 38, 26, 12, kOk);
                    }
                    fb.Text(mx + 10, my + 74, std::to_string(task.progress) + "%  " + task.statusLine, kText, mw - 20);
                    if (task.running) {
                        fb.Text(mx + 10, my + 96, zh ? "刷写中勿拔线 (按 Q 强制取消)" : "Do not unplug (Q to abort)", kWarn, mw - 20);
                    }
                }
            }

            fb.FillRect(0, kH - kHintH, kW, kHintH, kBar);
            std::string hint = (screen == Screen::Home)
                ? (std::string(I18n::Tr(StrKey::HintOpen)) + "  " + (zh ? "[Tab] EN" : "[Tab] 中文") + "  " + I18n::Tr(StrKey::HintExit))
                : (screen == Screen::OnlineCats)
                    ? (std::string(I18n::Tr(StrKey::HintOpen)) + "  " + (zh ? "[Tab] 同步官网" : "[Tab] Sync") + "  " + I18n::Tr(StrKey::HintBack))
                    : (screen == Screen::Online)
                        ? (std::string(I18n::Tr(StrKey::HintOpen)) + "  " + (zh ? "[Tab] 搜索" : "[Tab] Search") + "  " + I18n::Tr(StrKey::HintBack))
                        : (std::string(I18n::Tr(StrKey::HintOpen)) + "   " + I18n::Tr(StrKey::HintBack));
            fb.Text(6, kH - 7, hint, kAccent);
            fb.Present();
        }

        if (kbd >= 0) {
            pollfd pfd{kbd, POLLIN, 0};
            int pr = poll(&pfd, 1, 50);
            if (pr == 0 && modal == Modal::Progress) {
                if (++idleTicks >= 6) { idleTicks = 0; ++animTick; g_dirty = true; }
            }
            if (pr > 0 && (pfd.revents & POLLIN)) {
                input_event ev{};
                while (read(kbd, &ev, sizeof(ev)) == sizeof(ev)) {
                    if (ev.type != EV_KEY || ev.value == 0) continue;
                    if (modal == Modal::Progress) {
                        // Allow explicit Q abort if USB disconnected / hung (prevents permanent lock!)
                        if (ev.code == KEY_Q) {
                            pid_t cpid = g_childPid.load();
                            if (cpid > 0) kill(cpid, SIGKILL);
                        }
                        continue;
                    }

                    if (modal == Modal::Result) {
                        if (ev.code == KEY_ENTER || ev.code == KEY_SPACE || ev.code == KEY_ESC) {
                            modal = Modal::None;
                            if (screen == Screen::OnlineCats) {
                                reloadCatalog();
                                cursor = 0;
                            }
                            g_dirty = true;
                        }
                        continue;
                    }
                    if (modal == Modal::ConfirmFlash || modal == Modal::ConfirmErase) {
                        if (ev.code == KEY_F || ev.code == KEY_Z || ev.code == KEY_X || ev.code == KEY_C ||
                            ev.code == KEY_LEFT || ev.code == KEY_RIGHT) {
                            modalCursor = (modalCursor == 0) ? 1 : 0;
                            g_dirty = true;
                        } else if (ev.code == KEY_ESC || ev.code == KEY_BACKSPACE) {
                            modal = Modal::None;
                            g_dirty = true;
                        } else if (ev.code == KEY_ENTER || ev.code == KEY_KPENTER || ev.code == KEY_SPACE) {
                            if (modalCursor == 1 && !pendingPort.empty()) {
                                const EsptoolChoice esp = SelectEsptool(forceNoStub);
                                if (modal == Modal::ConfirmFlash) {
                                    startEsptoolTask(
                                        pendingBin.name,
                                        EsptoolRunner::BuildWriteFlashArgs(pendingPort, pendingBin.localPath, pendingOffset, esp.baud, esp.bin, esp.noStub)
                                    );
                                } else {
                                    startEsptoolTask(
                                        "Erase Flash",
                                        EsptoolRunner::BuildEraseFlashArgs(pendingPort, esp.bin, esp.noStub)
                                    );
                                }
                            } else {
                                modal = Modal::None;
                                g_dirty = true;
                            }
                        }
                        continue;
                    }

                    if (ev.code == KEY_UP || ev.code == KEY_LEFT ||
                        (!searchActive && (ev.code == KEY_F || ev.code == KEY_Z))) {
                        int n = (screen == Screen::Home) ? 4 :
                                (screen == Screen::OnlineCats) ? std::max(1, static_cast<int>(categories.size())) :
                                (screen == Screen::Local) ? std::max(1, static_cast<int>(localBins.size())) :
                                (screen == Screen::Online) ? std::max(1, static_cast<int>(filteredCatalog.size())) :
                                (screen == Screen::Detect) ? std::max(1, static_cast<int>(ports.size())) : 3;
                        cursor = (cursor - 1 + n) % n;
                        g_dirty = true;
                    } else if (ev.code == KEY_DOWN || ev.code == KEY_RIGHT ||
                               (!searchActive && (ev.code == KEY_X || ev.code == KEY_C))) {
                        int n = (screen == Screen::Home) ? 4 :
                                (screen == Screen::OnlineCats) ? std::max(1, static_cast<int>(categories.size())) :
                                (screen == Screen::Local) ? std::max(1, static_cast<int>(localBins.size())) :
                                (screen == Screen::Online) ? std::max(1, static_cast<int>(filteredCatalog.size())) :
                                (screen == Screen::Detect) ? std::max(1, static_cast<int>(ports.size())) : 3;
                        cursor = (cursor + 1) % n;
                        g_dirty = true;
                    } else if (ev.code == KEY_TAB) {
                        if (screen == Screen::Home) { I18n::ToggleLanguage(); g_dirty = true; }
                        else if (screen == Screen::OnlineCats) {
                            std::string cached = CachedCatalogPath();
                            size_t sl = cached.find_last_of('/');
                            if (sl != std::string::npos) {
                                std::string dir = cached.substr(0, sl);
                                if (system(("mkdir -p \"" + dir + "\"").c_str()) != 0) {}
                            }
                            startEsptoolTask("Sync Catalog", {"/usr/bin/curl", "-fL", "--progress-bar", "-o", cached, kOnlineCatalogUrl});
                        } else if (screen == Screen::Online) {
                            searchActive = !searchActive;
                            if (!searchActive) {
                                searchQuery.clear();
                                applyCatalogFilter(selectedCategory);
                                cursor = 0;
                            }
                            g_dirty = true;
                        } else if (screen == Screen::Tools) {
                            pendingOffset = (pendingOffset == "0x0") ? "0x10000" : "0x0";
                            g_dirty = true;
                        }
                    } else if (ev.code == KEY_ENTER || ev.code == KEY_KPENTER ||
                               (!searchActive && ev.code == KEY_SPACE)) {
                        if (screen == Screen::Home) {
                            if (cursor == 0) { screen = Screen::OnlineCats; cursor = 0; }
                            else if (cursor == 1) { localBins = FirmwareModel::ScanLocalBinFiles(DefaultFirmwareDirs()); screen = Screen::Local; cursor = 0; }
                            else if (cursor == 2) { ports = SerialPortModel::ScanPorts(); screen = Screen::Detect; cursor = 0; }
                            else if (cursor == 3) { screen = Screen::Tools; cursor = 0; }
                            g_dirty = true;
                        } else if (screen == Screen::OnlineCats && !categories.empty()) {
                            applyCatalogFilter(categories[static_cast<size_t>(cursor)].first);
                            screen = Screen::Online;
                            cursor = 0;
                            g_dirty = true;
                        } else if (screen == Screen::Online && !filteredCatalog.empty()) {
                            auto entry = filteredCatalog[static_cast<size_t>(cursor)];
                            std::string dst;
                            if (const char* home = std::getenv("HOME")) {
                                dst = std::string(home) + "/firmwares/" + entry.id + ".bin";
                            }
                            if (!dst.empty() && access(dst.c_str(), R_OK) == 0) {
                                ports = SerialPortModel::ScanPorts();
                                pendingPort = ports.empty() ? "" : ports.front().devicePath;
                                entry.localPath = dst;
                                pendingBin = entry;
                                pendingOffset = entry.offset;
                                modal = Modal::ConfirmFlash;
                                modalCursor = 0;
                                g_dirty = true;
                            } else if (!entry.url.empty() && entry.url.find(".bin") != std::string::npos && !dst.empty()) {
                                startEsptoolTask("DL: " + entry.name, {"/usr/bin/curl", "-fL", "--progress-bar", "-o", dst, entry.url});
                            } else {
                                std::lock_guard<std::mutex> lock(taskMtx);
                                task = TaskState{};
                                task.finished = true;
                                task.success = false;
                                task.progress = 0;
                                task.title = entry.name;
                                task.statusLine = (I18n::GetLanguage() == Language::ZH) ? "请在 firmwares.json 填入 .bin 直链" : "Set direct .bin URL in firmwares.json";
                                modal = Modal::Result;
                                g_dirty = true;
                            }
                        } else if (screen == Screen::Local && !localBins.empty()) {
                            ports = SerialPortModel::ScanPorts();
                            pendingPort = ports.empty() ? "" : ports.front().devicePath;
                            pendingBin = localBins[static_cast<size_t>(cursor)];
                            modal = Modal::ConfirmFlash;
                            modalCursor = 0;
                            g_dirty = true;
                        } else if (screen == Screen::Tools) {
                            if (cursor == 0) {
                                ports = SerialPortModel::ScanPorts();
                                pendingPort = ports.empty() ? "" : ports.front().devicePath;
                                modal = Modal::ConfirmErase;
                                modalCursor = 0;
                                g_dirty = true;
                            } else if (cursor == 1) {
                                pendingOffset = (pendingOffset == "0x0") ? "0x10000" : "0x0";
                                g_dirty = true;
                            } else if (cursor == 2) {
                                forceNoStub = !forceNoStub;
                                g_dirty = true;
                            }
                        }
                    } else if (ev.code == KEY_BACKSPACE && searchActive && screen == Screen::Online) {
                        if (!searchQuery.empty()) {
                            searchQuery.pop_back();
                            applyCatalogFilter(selectedCategory);
                            cursor = 0;
                        } else {
                            searchActive = false;
                        }
                        g_dirty = true;
                    } else if (ev.code == KEY_ESC || ev.code == KEY_BACKSPACE) {
                        if (searchActive) {
                            searchActive = false;
                            searchQuery.clear();
                            applyCatalogFilter(selectedCategory);
                            cursor = 0;
                            g_dirty = true;
                        } else if (screen == Screen::Home) g_running = false;
                        else if (screen == Screen::Online) { screen = Screen::OnlineCats; cursor = 0; g_dirty = true; }
                        else { screen = Screen::Home; cursor = 0; g_dirty = true; }
                    } else if (searchActive && screen == Screen::Online) {
                        char ch = KeyCodeToChar(ev.code);
                        if (ch != 0) {
                            searchQuery.push_back(ch);
                            applyCatalogFilter(selectedCategory);
                            cursor = 0;
                            g_dirty = true;
                        }
                    }
                }
            }
        } else {
            usleep(50000);
        }
    }

    if (kbd >= 0) {
        if (grabbed) ioctl(kbd, EVIOCGRAB, 0);
        close(kbd);
    }
    return 0;
}
