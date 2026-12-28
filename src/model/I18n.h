#pragma once

namespace zeroflasher {

enum class Language { EN, ZH };

enum class StrKey {
    AppTitle,
    MenuOnline,
    MenuOnlineDesc,
    MenuLocal,
    MenuLocalDesc,
    MenuDetect,
    MenuDetectDesc,
    MenuTools,
    MenuToolsDesc,
    HintOpen,
    HintBack,
    HintExit,
    HintFlash,
    HintCancel,
    NoPortFound,
    ChipMismatch,
    FlashSuccess,
    FlashFailed,
    PowerWarning
};

class I18n {
public:
    static Language GetLanguage();
    static void SetLanguage(Language lang);
    static void ToggleLanguage();
    static const char* Tr(StrKey key);
};

} // namespace zeroflasher
