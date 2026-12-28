#include "model/I18n.h"

namespace zeroflasher {
namespace {
Language g_lang = Language::EN;
}

Language I18n::GetLanguage() { return g_lang; }
void I18n::SetLanguage(Language lang) { g_lang = lang; }
void I18n::ToggleLanguage() { g_lang = (g_lang == Language::EN) ? Language::ZH : Language::EN; }

const char* I18n::Tr(StrKey key) {
    const bool zh = (g_lang == Language::ZH);
    switch (key) {
        case StrKey::AppTitle: return zh ? "Zero 刷机" : "Zero Flasher";
        case StrKey::MenuOnline: return zh ? "在线固件库" : "Online Library";
        case StrKey::MenuOnlineDesc: return zh ? "下载并刷入精选固件" : "Download & flash firmware";
        case StrKey::MenuLocal: return zh ? "TF 卡 / 本地" : "TF / Local .bin";
        case StrKey::MenuLocalDesc: return zh ? "离线刷入 .bin 文件" : "Flash local .bin files";
        case StrKey::MenuDetect: return zh ? "检测连接设备" : "Detect Device";
        case StrKey::MenuDetectDesc: return zh ? "识别串口与芯片型号" : "Check USB port & chip";
        case StrKey::MenuTools: return zh ? "擦除 / 救砖" : "Erase / Rescue";
        case StrKey::MenuToolsDesc: return zh ? "清空 Flash 恢复设备" : "Erase flash memory";
        case StrKey::HintOpen: return zh ? "[Enter] 打开" : "[Enter] Open";
        case StrKey::HintBack: return zh ? "[Esc] 返回" : "[Esc] Back";
        case StrKey::HintExit: return zh ? "[Esc] 退出" : "[Esc] Exit";
        case StrKey::HintFlash: return zh ? "[Enter] 开始刷入" : "[Enter] Flash";
        case StrKey::HintCancel: return zh ? "[Esc] 取消" : "[Esc] Cancel";
        case StrKey::NoPortFound: return zh ? "未检测到设备，请用数据线连接" : "No USB serial device found";
        case StrKey::ChipMismatch: return zh ? "芯片型号不匹配，已拦截!" : "Chip mismatch! Blocked.";
        case StrKey::FlashSuccess: return zh ? "刷写成功，设备已重启!" : "Flash complete!";
        case StrKey::FlashFailed: return zh ? "刷写失败，请检查连线/下载模式" : "Flash failed. Check cable/BOOT.";
        case StrKey::PowerWarning: return zh ? "请确保电量>40%，刷写中勿拔线" : "Keep battery >40%, do not unplug";
    }
    return "";
}

} // namespace zeroflasher
