#pragma once

/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 theme 模块的主题与本地化接口，包含：

    主题                Theme
    帮助项              HelpItem
    本地化文案            L10n
    生成文案            makeL10n()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <cstdint>                     // uint64_t
#include <string>                      // std::string
#include <utility>                     // std::pair
#include <vector>                      // std::vector

//============ include-(END) ============


namespace tui {

//============ Theme-(START) ============

/*
    Theme说明：
    1.终端界面的主题：颜色属性、边框/提示符字形、spinner 帧
    2.init() 根据环境变量与终端能力初始化
*/
struct Theme {
    bool color = false;
    bool unicode = true;
    bool dark = true;

    int attrNormal = 0;
    int attrBrand = 0;
    int attrBrandPill = 0;
    int attrUser = 0;
    int attrAssistant = 0;
    int attrThinking = 0;
    int attrTool = 0;
    int attrError = 0;
    int attrInfo = 0;
    int attrMuted = 0;
    int attrBorder = 0;
    int attrCode = 0;
    int attrHeading = 0;
    int attrQuote = 0;
    int attrBold = 0;

    std::string hline, vline, tl, tr, bl, br;
    std::string userBar;
    std::string bulletPoint, bulletGlyph, ruleGlyph;
    std::string thinkingGlyph, toolGlyph, errorGlyph, infoGlyph;
    std::string focusGlyph, maskGlyph, scrollThumb, separator, ellipsis;
    std::string codeGutter;
    std::vector<std::string> spinner;

    void init();
};

//============ Theme-(END) ============


//============ HelpItem-(START) ============

/*
    HelpItem说明：
    1.帮助界面里的一条快捷键说明（key + desc）
*/
struct HelpItem {
    std::string key;
    std::string desc;
};

//============ HelpItem-(END) ============


//============ L10n-(START) ============

/*
    L10n说明：
    1.界面的中英文文案
    2.zh 表示是否使用中文；其余字段为各类提示文本
*/
struct L10n {
    bool zh = false;

    std::string version;
    std::string setupTitle;
    std::string setupSubtitle;
    std::string providerLabel;
    std::string providerHint;
    std::string apiKeyLabel;
    std::string apiKeyHint;
    std::string modelLabel;
    std::string modelHint;
    std::string apiKeyNote;
    std::string back;
    std::string exitLabel;
    std::string startLabel;

    std::string ready;
    std::string thinkingStatus;
    std::string toolStatus;

    std::string you;
    std::string assistant;
    std::string thinking;
    std::string tool;
    std::string error;
    std::string info;

    std::string inputTitle;
    std::string inputPlaceholder;

    std::string charsUnit;
    std::string linesUnit;
    std::string expand;
    std::string collapse;
    std::string noOutput;

    std::string validateProvider;
    std::string validateApiKey;
    std::string validateModel;

    std::string cancelled;
    std::string cancelling;
    std::string providerUpdated;
    std::string sessionCleared;
    std::string unknownCommand;
    std::string busyNotice;
    std::string ctrlCAgain;
    std::string modelLabelNotice;

    std::string terminalTooSmall;
    std::string needAtLeast;
    std::string localeEncodingWarning;
    std::string consoleCjkWarning;

    std::string zoomLabel;
    std::string zoomAuto;
    std::string thinkingShown;
    std::string thinkingHidden;
    std::string toolsShown;
    std::string toolsHidden;

    std::string welcomeTip;
    std::string welcomeModelLabel;
    std::string helpTitle;

    // 会话侧栏
    std::string sessionsTitle;
    std::string noSessions;
    std::string untitledSession;
    std::string sessionCreated;
    std::string sessionSwitched;
    std::string sessionLoadFailed;
    std::string sessionDeleted;
    std::string sessionDeleteFailed;
    std::string deleteConfirm;
    std::string sidebarTooNarrow;

    // 停止与预留控件
    std::string escAgainToStop;
    std::string thinkingLabel;
    std::string notImplemented;
    std::string modelSelectUnimplemented;
    std::string thinkingSelectUnimplemented;

    std::vector<std::pair<std::string, std::string>> chatHints;
    std::vector<std::pair<std::string, std::string>> sidebarHints;
    std::vector<std::pair<std::string, std::string>> setupHints;
    std::vector<HelpItem> helpItems;

    std::string thinkingCollapsed(size_t chars) const;
    std::string toolMore(size_t lines) const;
    std::string zoomNotice(float scale) const;
    std::string sessionsMore(size_t count) const;
    std::string relativeTime(long long secondsAgo) const;
    std::string turnStepStats(uint64_t turns, uint64_t steps) const;
    std::string cacheHit(int percent) const;
    std::string contextUsage(int percent) const;
};

//============ L10n-(END) ============


//============ makeL10n()-(START) ============

/*
    makeL10n()说明：
    1.按 detectZh() 的结果生成中文或英文的全部界面文案；由 App::run 调用
*/
L10n makeL10n();

//============ makeL10n()-(END) ============

} // namespace tui
