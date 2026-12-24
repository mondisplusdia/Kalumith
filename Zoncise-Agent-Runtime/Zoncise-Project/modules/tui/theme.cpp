/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 theme 模块的主题与本地化实现，包含：

    环境变量判断          envFalsey(value)
    主题/语言探测         detectDarkTheme() / detectUnicode() / detectZh()
    初始化主题            Theme::init()
    生成文案              makeL10n()

========================================================
*/


//============ include-(START) ============

//--------系统区--------
#include <langinfo.h>

//--------工具区--------
#include <algorithm>
#include <cctype>
#include <cmath>
#include <clocale>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

//--------引用区--------
#include "theme.hpp"
#include "curses_wide.hpp"

//============ include-(END) ============


namespace tui {
namespace {

//============ PairId-(START) ============

/*
    PairId说明：
    1.ncurses 颜色对编号
*/
enum PairId {
    PAIR_USER = 1,
    PAIR_ASSISTANT,
    PAIR_TOOL,
    PAIR_ERROR,
    PAIR_INFO,
    PAIR_CODE,
    PAIR_BRAND,
    PAIR_BRAND_PILL,
    PAIR_QUOTE
};

//============ PairId-(END) ============


//============ envFalsey()-(START) ============

/*
    envFalsey()说明：
    1.判断环境变量值是否为空/0/false/no/off，用于 ZONCISE_ASCII 等开关
    2.调用方式：detectUnicode / Theme::init 判断环境变量时调用
*/
bool envFalsey(const char* value) {
    if (!value) return false;
    if (value[0] == '\0') return true;
    if (std::strcmp(value, "0") == 0) return true;
    std::string s(value);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s == "false" || s == "no" || s == "off";
}

//============ envFalsey()-(END) ============


//============ detectDarkTheme()-(START) ============

/*
    detectDarkTheme()说明：
    1.根据 ZONCISE_THEME 与 COLORFGBG 判断使用深色还是浅色主题，默认深色；由 Theme::init 调用
    2.调用方式：Theme::init 内部调用
*/
bool detectDarkTheme() {
    if (const char* theme = std::getenv("ZONCISE_THEME")) {
        std::string s(theme);
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (s == "light") return false;
        if (s == "dark") return true;
    }
    if (const char* fbg = std::getenv("COLORFGBG")) {
        const char* last = std::strrchr(fbg, ';');
        const char* p = last ? last + 1 : fbg;
        char* end = nullptr;
        long bg = std::strtol(p, &end, 10);
        if (end != p) return bg < 7;
    }
    return true;
}

//============ detectDarkTheme()-(END) ============


//============ detectUnicode()-(START) ============

/*
    detectUnicode()说明：
    1.根据 ZONCISE_ASCII 与终端编码判断是否启用 Unicode 字形；由 Theme::init 调用
    2.调用方式：Theme::init 内部调用
*/
bool detectUnicode() {
    if (const char* ascii = std::getenv("ZONCISE_ASCII")) {
        return envFalsey(ascii);
    }
    const char* codeset = nl_langinfo(CODESET);
    if (codeset) {
        std::string s(codeset);
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (s == "utf-8" || s == "utf8") return true;
    }
    return false;
}

//============ detectUnicode()-(END) ============


//============ containsZh()-(START) ============

/*
    containsZh()说明：
    1.判断环境变量值是否包含中文语言标记 zh
    2.调用方式：detectZh 内部调用
*/
bool containsZh(const char* value) {
    if (!value) return false;
    std::string s(value);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s.find("zh") != std::string::npos;
}

//============ containsZh()-(END) ============


//============ containsEn()-(START) ============

/*
    containsEn()说明：
    1.判断环境变量值是否包含英文语言标记 en
    2.调用方式：detectZh 内部调用
*/
bool containsEn(const char* value) {
    if (!value) return false;
    std::string s(value);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s.find("en") != std::string::npos;
}

//============ containsEn()-(END) ============


//============ detectZh()-(START) ============

/*
    detectZh()说明：
    1.根据 ZONCISE_LANG 与 locale 环境变量判断界面语言；由 makeL10n 调用
    2.调用方式：makeL10n 内部调用
*/
bool detectZh() {
    if (const char* lang = std::getenv("ZONCISE_LANG")) {
        if (containsZh(lang)) return true;
        if (containsEn(lang)) return false;
    }
    const char* vars[] = {"LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE"};
    for (const char* name : vars) {
        const char* value = std::getenv(name);
        if (!value || !*value) continue;
        if (containsZh(value)) return true;
        if (containsEn(value)) return false;
    }
    return false;
}

//============ detectZh()-(END) ============


//============ setPair()-(START) ============

/*
    setPair()说明：
    1.调用 init_pair 注册一个 ncurses 颜色对（终端调色板过小时忽略失败）
    2.调用方式：Theme::init 注册每个颜色对时调用
*/
void setPair(int pair, int fg, int bg) {
    if (init_pair(static_cast<short>(pair), static_cast<short>(fg), static_cast<short>(bg)) == ERR) {
        // A terminal with a tiny palette can reject some pairs; the attributes
        // still keep the UI usable.
    }
}

//============ setPair()-(END) ============


} // namespace


//============ Theme::init()-(START) ============

/*
    Theme::init()说明：
    1.根据终端颜色能力与主题设置初始化所有颜色属性、边框/提示符字形和 spinner 帧；由 App 构造时调用
    2.调用方式：App::run 初始化界面时调用 theme_.init()
*/
void Theme::init() {
    dark = detectDarkTheme();
    unicode = detectUnicode();

    int italic = 0;
#ifdef A_ITALIC
    italic = A_ITALIC;
#endif

    const char* noColor = std::getenv("NO_COLOR");
    const bool wantColor = has_colors() && !(noColor && !envFalsey(noColor));
    color = wantColor;

    attrNormal = 0;
    attrBold = A_BOLD;
    attrMuted = A_DIM;
    attrBorder = A_DIM;
    attrThinking = A_DIM | italic;

    if (wantColor) {
        start_color();
        const bool defaultBackground = (use_default_colors() == OK);
        const int bg = defaultBackground ? -1 : COLOR_BLACK;

        int brand = COLOR_BLUE;
        int user = COLOR_CYAN;
        int assistant = COLOR_GREEN;
        int tool = COLOR_YELLOW;
        int error = COLOR_RED;
        int info = COLOR_CYAN;
        int code = COLOR_YELLOW;
        int quote = COLOR_BLUE;

        if (COLORS >= 256) {
            if (dark) {
                brand = 63;      // close to DeepSeek blue
                user = 75;
                assistant = 114;
                tool = 221;
                error = 203;
                info = 80;
                code = 180;
                quote = 245;
            } else {
                brand = 25;
                user = 27;
                assistant = 28;
                tool = 136;
                error = 160;
                info = 30;
                code = 94;
                quote = 240;
            }
        } else if (dark) {
            brand = COLOR_CYAN;
            user = COLOR_CYAN;
            assistant = COLOR_GREEN;
            tool = COLOR_YELLOW;
            error = COLOR_RED;
            info = COLOR_CYAN;
            code = COLOR_YELLOW;
            quote = COLOR_BLUE;
        } else {
            brand = COLOR_BLUE;
            user = COLOR_BLUE;
            assistant = COLOR_GREEN;
            tool = COLOR_YELLOW;
            error = COLOR_RED;
            info = COLOR_CYAN;
            code = COLOR_YELLOW;
            quote = COLOR_BLUE;
        }

        setPair(PAIR_USER, user, bg);
        setPair(PAIR_ASSISTANT, assistant, bg);
        setPair(PAIR_TOOL, tool, bg);
        setPair(PAIR_ERROR, error, bg);
        setPair(PAIR_INFO, info, bg);
        setPair(PAIR_CODE, code, bg);
        setPair(PAIR_BRAND, brand, bg);
        setPair(PAIR_BRAND_PILL, COLOR_WHITE, brand);
        setPair(PAIR_QUOTE, quote, bg);

        attrBrand = COLOR_PAIR(PAIR_BRAND) | A_BOLD;
        attrBrandPill = COLOR_PAIR(PAIR_BRAND_PILL) | A_BOLD;
        attrUser = COLOR_PAIR(PAIR_USER) | A_BOLD;
        attrAssistant = COLOR_PAIR(PAIR_ASSISTANT) | A_BOLD;
        attrTool = COLOR_PAIR(PAIR_TOOL) | A_BOLD;
        attrError = COLOR_PAIR(PAIR_ERROR) | A_BOLD;
        attrInfo = COLOR_PAIR(PAIR_INFO);
        attrCode = COLOR_PAIR(PAIR_CODE);
        attrHeading = COLOR_PAIR(PAIR_BRAND) | A_BOLD;
        attrQuote = COLOR_PAIR(PAIR_QUOTE) | italic;
    } else {
        attrBrand = A_BOLD;
        attrBrandPill = A_REVERSE | A_BOLD;
        attrUser = A_BOLD;
        attrAssistant = A_BOLD;
        attrTool = A_BOLD;
        attrError = A_BOLD;
        attrInfo = A_BOLD;
        attrCode = A_BOLD;
        attrHeading = A_BOLD | A_UNDERLINE;
        attrQuote = A_DIM | italic;
    }

    if (unicode) {
        hline = "─";
        vline = "│";
        tl = "╭";
        tr = "╮";
        bl = "╰";
        br = "╯";
        userBar = "▌ ";
        bulletPoint = "•";
        bulletGlyph = "• ";
        ruleGlyph = "─";
        thinkingGlyph = "◇ ";
        toolGlyph = "⚙ ";
        errorGlyph = "✕ ";
        infoGlyph = "ℹ ";
        focusGlyph = "▸";
        maskGlyph = "•";
        scrollThumb = "█";
        separator = "·";
        ellipsis = "…";
        codeGutter = "│ ";
        spinner = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    } else {
        hline = "-";
        vline = "|";
        tl = "+";
        tr = "+";
        bl = "+";
        br = "+";
        userBar = "| ";
        bulletPoint = "*";
        bulletGlyph = "- ";
        ruleGlyph = "-";
        thinkingGlyph = "~ ";
        toolGlyph = "# ";
        errorGlyph = "x ";
        infoGlyph = "i ";
        focusGlyph = ">";
        maskGlyph = "*";
        scrollThumb = "#";
        separator = "|";
        ellipsis = "...";
        codeGutter = "| ";
        spinner = {"|", "/", "-", "\\"};
    }
}

//============ Theme::init()-(END) ============


//============ L10n::thinkingCollapsed()-(START) ============

/*
    L10n::thinkingCollapsed()说明：
    1.生成“思考已折叠”的提示文本，包含字数与 Ctrl+T 展开提示
    2.调用方式：tui.cpp 渲染折叠的思考条目时调用
*/
std::string L10n::thinkingCollapsed(size_t chars) const {
    const std::string sep = zh ? " · " : " - ";
    return thinking + sep + std::to_string(chars) + " " + charsUnit + sep + "Ctrl+T " + expand;
}

//============ L10n::thinkingCollapsed()-(END) ============


//============ L10n::toolMore()-(START) ============

/*
    L10n::toolMore()说明：
    1.生成“工具输出还有更多行”的提示文本，包含行数与 Ctrl+O 展开提示
    2.调用方式：tui.cpp 渲染折叠的工具输出时调用
*/
std::string L10n::toolMore(size_t lines) const {
    const std::string sep = zh ? " · " : " - ";
    const std::string dots = zh ? "…" : "...";
    return dots + " " + std::to_string(lines) + " " + linesUnit + sep + "Ctrl+O " + expand;
}

//============ L10n::toolMore()-(END) ============


//============ L10n::zoomNotice()-(START) ============

/*
    L10n::zoomNotice()说明：
    1.生成当前布局缩放比例的提示文本（百分比）
    2.调用方式：App::changeZoom / resetZoom 显示缩放提示时调用
*/
std::string L10n::zoomNotice(float scale) const {
    return zoomLabel + " " + std::to_string(static_cast<int>(std::lround(scale * 100.0f))) + "%";
}

//============ L10n::zoomNotice()-(END) ============


//============ L10n::sessionsMore()-(START) ============

/*
    L10n::sessionsMore()说明：
    1.生成会话侧栏“展开其余 N 个会话”的提示文本
    2.调用方式：tui.cpp 绘制会话侧栏时调用
*/
std::string L10n::sessionsMore(size_t count) const {
    if (zh) return "展开其余 " + std::to_string(count) + " 个会话";
    return "Show " + std::to_string(count) + " more";
}

//============ L10n::sessionsMore()-(END) ============


//============ L10n::relativeTime()-(START) ============

/*
    L10n::relativeTime()说明：
    1.把“距今秒数”格式化为刚刚/分钟/小时/天/个月
    2.调用方式：tui.cpp 绘制会话侧栏的时间列时调用
*/
std::string L10n::relativeTime(long long secondsAgo) const {
    if (secondsAgo < 60) return zh ? "刚刚" : "just now";
    if (secondsAgo < 3600) {
        return std::to_string(secondsAgo / 60) + (zh ? "分钟" : " min");
    }
    if (secondsAgo < 86400LL) {
        return std::to_string(secondsAgo / 3600) + (zh ? "小时" : " h");
    }
    if (secondsAgo < 86400LL * 30) {
        return std::to_string(secondsAgo / 86400LL) + (zh ? "天" : " d");
    }
    return std::to_string(secondsAgo / (86400LL * 30)) + (zh ? "个月" : " mo");
}

//============ L10n::relativeTime()-(END) ============


//============ L10n::turnStepStats()-(START) ============

/*
    L10n::turnStepStats()说明：
    1.生成“N 轮 M 步”的统计文本
    2.调用方式：tui.cpp 绘制统计栏时调用
*/
std::string L10n::turnStepStats(uint64_t turns, uint64_t steps) const {
    if (zh) {
        return std::to_string(turns) + "轮" + std::to_string(steps) + "步";
    }
    return std::to_string(turns) + (turns == 1 ? " turn" : " turns") + " · " +
           std::to_string(steps) + (steps == 1 ? " step" : " steps");
}

//============ L10n::turnStepStats()-(END) ============


//============ L10n::cacheHit()-(START) ============

/*
    L10n::cacheHit()说明：
    1.生成缓存命中率文本
    2.调用方式：tui.cpp 绘制统计栏时调用
*/
std::string L10n::cacheHit(int percent) const {
    if (zh) return "缓存命中 " + std::to_string(percent) + "%";
    return "cache hit " + std::to_string(percent) + "%";
}

//============ L10n::cacheHit()-(END) ============


//============ L10n::contextUsage()-(START) ============

/*
    L10n::contextUsage()说明：
    1.生成上下文窗口占用百分比文本
    2.调用方式：tui.cpp 绘制统计栏时调用
*/
std::string L10n::contextUsage(int percent) const {
    if (zh) return "上下文 " + std::to_string(percent) + "%";
    return "context " + std::to_string(percent) + "%";
}

//============ L10n::contextUsage()-(END) ============


//============ makeL10n()-(START) ============

/*
    makeL10n()说明：
    1.按 detectZh() 的结果生成中文或英文的全部界面文案；由 App::run 调用
    2.调用方式：App::run 初始化本地化时调用
*/
L10n makeL10n() {
    L10n l;
    l.zh = detectZh();
    l.version = "v0.1-1";

    if (l.zh) {
        l.setupTitle = "配置模型服务";
        l.setupSubtitle = "OpenAI 兼容的终端智能体";
        l.providerLabel = "模型服务地址";
        l.providerHint = "https://api.deepseek.com 或 https://.../v1";
        l.apiKeyLabel = "API 密钥";
        l.apiKeyHint = "sk-...";
        l.modelLabel = "模型 ID";
        l.modelHint = "deepseek-chat";
        l.apiKeyNote = "API 密钥仅保存在本次运行的内存中，不会写入磁盘";
        l.back = "返回";
        l.exitLabel = "退出";
        l.startLabel = "开始";

        l.ready = "就绪";
        l.thinkingStatus = "思考中";
        l.toolStatus = "执行工具";

        l.you = "你";
        l.assistant = "助手";
        l.thinking = "思考";
        l.tool = "工具";
        l.error = "错误";
        l.info = "提示";

        l.inputTitle = "消息";
        l.inputPlaceholder = "输入消息…";

        l.charsUnit = "字";
        l.linesUnit = "行";
        l.expand = "展开";
        l.collapse = "收起";
        l.noOutput = "（无输出）";

        l.validateProvider = "请输入模型服务地址";
        l.validateApiKey = "请输入 API 密钥";
        l.validateModel = "请输入模型 ID";

        l.cancelled = "已取消";
        l.cancelling = "正在取消…";
        l.providerUpdated = "模型服务已更新";
        l.sessionCleared = "会话已清空";
        l.unknownCommand = "未知命令。输入 /help 查看可用命令。";
        l.busyNotice = "正在生成，请稍候，或连按两次 Esc 停止。";
        l.ctrlCAgain = "再按一次 Ctrl+C 退出";
        l.modelLabelNotice = "模型";

        l.terminalTooSmall = "终端窗口太小";
        l.needAtLeast = "至少需要 30×8";
        l.localeEncodingWarning = "当前终端编码不是 UTF-8，中文可能无法正常显示；请设置 LANG=zh_CN.UTF-8";
        l.consoleCjkWarning = "Linux console fonts have no CJK glyphs; use a terminal emulator or fbterm/kmscon.";

        l.zoomLabel = "布局缩放";
        l.zoomAuto = "布局缩放：自动";
        l.thinkingShown = "已展开思考过程";
        l.thinkingHidden = "已收起思考过程";
        l.toolsShown = "已展开工具输出";
        l.toolsHidden = "已收起工具输出";

        l.welcomeTip = "输入消息并按 Enter 开始";
        l.welcomeModelLabel = "模型";
        l.helpTitle = "快捷键";

        l.sessionsTitle = "会话";
        l.noSessions = "暂无会话";
        l.untitledSession = "未命名会话";
        l.sessionCreated = "已新建会话";
        l.sessionSwitched = "已切换会话";
        l.sessionLoadFailed = "会话加载失败";
        l.sessionDeleted = "已删除会话";
        l.sessionDeleteFailed = "删除会话失败";
        l.deleteConfirm = "再按一次 d 删除此会话";
        l.sidebarTooNarrow = "终端太窄，无法显示会话侧栏（至少 80 列）";
        l.escAgainToStop = "再按一次 Esc 停止生成";
        l.thinkingLabel = "思考";
        l.notImplemented = "未实现";
        l.modelSelectUnimplemented = "模型选择尚未实现（预留）";
        l.thinkingSelectUnimplemented = "思考等级尚未实现（预留）";

        l.chatHints = {
            {"Enter", "发送"},
            {"Ctrl+J", "换行"},
            {"Esc", "停止(×2)"},
            {"PgUp/PgDn", "滚动"},
            {"F1", "帮助"},
            {"Ctrl+Q", "退出"},
            {"Ctrl+P", "设置"},
            {"Ctrl+T", "思考"},
            {"Ctrl+O", "工具"},
            {"Ctrl+B", "会话"},
            {"Ctrl+N", "新会话"},
        };
        l.sidebarHints = {
            {"Enter", "打开"},
            {"n", "新建"},
            {"d", "删除"},
            {"e", "展开"},
            {"Ctrl+P", "设置"},
            {"Esc", "返回"},
            {"Ctrl+B", "关闭"},
            {"Ctrl+Q", "退出"},
        };
        l.setupHints = {
            {"Tab", "切换"},
            {"Enter", "下一项"},
            {"Esc", "退出"},
            {"Ctrl+S", "开始"},
            {"Ctrl+E", "密钥"},
            {"F1", "帮助"},
            {"Ctrl+Q", "退出"},
        };
        l.helpItems = {
            {"Enter", "发送消息"},
            {"Ctrl+J", "插入换行"},
            {"↑ / ↓", "输入历史"},
            {"PageUp / PageDown", "滚动对话"},
            {"Esc", "停止生成（连按两次）"},
            {"Ctrl+B", "打开 / 关闭会话侧栏"},
            {"Ctrl+N", "新建会话"},
            {"d", "删除选中会话（连按两次确认）"},
            {"e", "展开 / 收起会话列表"},
            {"F5", "模型选择（未实现，预留）"},
            {"F6", "思考等级（未实现，预留）"},
            {"Ctrl+P", "切换模型服务"},
            {"Ctrl+T", "展开 / 收起思考过程"},
            {"Ctrl+O", "展开 / 收起工具输出"},
            {"Ctrl+U", "清空输入"},
            {"Ctrl+L", "重绘屏幕"},
            {"F1", "打开 / 关闭帮助"},
            {"F2 / F3", "放大 / 缩小布局（F4 恢复自动）"},
            {"Ctrl+Q", "退出"},
            {"", "斜杠命令：/help  /clear  /new  /model <id>  /settings  /diag  /exit"},
            {"", "环境变量：ZONCISE_PROVIDER、ZONCISE_API_KEY、ZONCISE_MODEL"},
            {"", "ZONCISE_UI_SCALE=auto|1.0、ZONCISE_THEME=dark|light、ZONCISE_ASCII=1"},
            {"", "统计：ZONCISE_CONTEXT_WINDOW=<token 数> 设定上下文窗口大小（默认 128000）；ZONCISE_TOOL_TIMEOUT=<秒> 设定工具超时（默认 120）。"},
            {"", "布局随终端列数调整。放大文字请用终端缩放，Linux TTY 请设置控制台字体。"},
            {"", "若中文显示为方块或空白：请使用 UTF-8 终端，并确保终端字体支持中文（Linux 控制台默认字体不含中文字形）。"},
            {"", "诊断：ZONCISE_DEBUG=1 ./build/main 会在 stderr 输出 locale、TERM、行列数和布局比例。"},
            {"", "API 密钥只保存在本次进程内存中，不写入磁盘。"},
        };
    } else {
        l.setupTitle = "Model provider";
        l.setupSubtitle = "OpenAI-compatible terminal agent";
        l.providerLabel = "Provider URL";
        l.providerHint = "https://api.deepseek.com or https://.../v1";
        l.apiKeyLabel = "API key";
        l.apiKeyHint = "sk-...";
        l.modelLabel = "Model ID";
        l.modelHint = "deepseek-chat";
        l.apiKeyNote = "The API key is kept in memory for this run only, never written to disk";
        l.back = "Back";
        l.exitLabel = "Exit";
        l.startLabel = "Start";

        l.ready = "Ready";
        l.thinkingStatus = "Thinking";
        l.toolStatus = "Running tool";

        l.you = "You";
        l.assistant = "Assistant";
        l.thinking = "Thinking";
        l.tool = "Tool";
        l.error = "Error";
        l.info = "Info";

        l.inputTitle = "Message";
        l.inputPlaceholder = "Type a message...";

        l.charsUnit = "chars";
        l.linesUnit = "lines";
        l.expand = "expand";
        l.collapse = "collapse";
        l.noOutput = "(no output)";

        l.validateProvider = "Please enter a provider URL";
        l.validateApiKey = "Please enter an API key";
        l.validateModel = "Please enter a model ID";

        l.cancelled = "Cancelled";
        l.cancelling = "Cancelling...";
        l.providerUpdated = "Provider updated";
        l.sessionCleared = "Session cleared";
        l.unknownCommand = "Unknown command. Type /help for available commands.";
        l.busyNotice = "Still generating - wait or press Esc twice to stop.";
        l.ctrlCAgain = "Press Ctrl+C again to quit";
        l.modelLabelNotice = "Model";

        l.terminalTooSmall = "Terminal too small";
        l.needAtLeast = "Need at least 30x8";
        l.localeEncodingWarning = "The terminal encoding is not UTF-8; Chinese may not display correctly. Set LANG=zh_CN.UTF-8.";
        l.consoleCjkWarning = "Linux console fonts have no CJK glyphs; use a terminal emulator or fbterm/kmscon.";

        l.zoomLabel = "Layout scale";
        l.zoomAuto = "Layout scale: auto";
        l.thinkingShown = "Thinking expanded";
        l.thinkingHidden = "Thinking collapsed";
        l.toolsShown = "Tool output expanded";
        l.toolsHidden = "Tool output collapsed";

        l.welcomeTip = "Type a message and press Enter to begin";
        l.welcomeModelLabel = "Model";
        l.helpTitle = "Shortcuts";

        l.sessionsTitle = "Sessions";
        l.noSessions = "No sessions";
        l.untitledSession = "Untitled session";
        l.sessionCreated = "New session created";
        l.sessionSwitched = "Session loaded";
        l.sessionLoadFailed = "Failed to load session";
        l.sessionDeleted = "Session deleted";
        l.sessionDeleteFailed = "Failed to delete session";
        l.deleteConfirm = "Press d again to delete this session";
        l.sidebarTooNarrow = "Terminal too narrow for the session sidebar (need 80 cols)";
        l.escAgainToStop = "Press Esc again to stop generation";
        l.thinkingLabel = "Thinking";
        l.notImplemented = "not implemented";
        l.modelSelectUnimplemented = "Model selection is not implemented yet (reserved)";
        l.thinkingSelectUnimplemented = "Thinking level is not implemented yet (reserved)";

        l.chatHints = {
            {"Enter", "send"},
            {"Ctrl+J", "newline"},
            {"Esc", "stop (×2)"},
            {"PgUp/PgDn", "scroll"},
            {"F1", "help"},
            {"Ctrl+Q", "quit"},
            {"Ctrl+P", "settings"},
            {"Ctrl+T", "thinking"},
            {"Ctrl+O", "tools"},
            {"Ctrl+B", "sessions"},
            {"Ctrl+N", "new session"},
        };
        l.sidebarHints = {
            {"Enter", "open"},
            {"n", "new"},
            {"d", "delete"},
            {"e", "expand"},
            {"Ctrl+P", "settings"},
            {"Esc", "back"},
            {"Ctrl+B", "close"},
            {"Ctrl+Q", "quit"},
        };
        l.setupHints = {
            {"Tab", "switch"},
            {"Enter", "next"},
            {"Esc", "exit"},
            {"Ctrl+S", "start"},
            {"Ctrl+E", "key"},
            {"F1", "help"},
            {"Ctrl+Q", "quit"},
        };
        l.helpItems = {
            {"Enter", "Send message"},
            {"Ctrl+J", "Insert newline"},
            {"Up / Down", "Input history"},
            {"PageUp / PageDown", "Scroll conversation"},
            {"Esc", "Stop generation (press twice)"},
            {"Ctrl+B", "Open / close session sidebar"},
            {"Ctrl+N", "New session"},
            {"d", "Delete selected session (press twice to confirm)"},
            {"e", "Expand / collapse session list"},
            {"F5", "Model selection (not implemented, reserved)"},
            {"F6", "Thinking level (not implemented, reserved)"},
            {"Ctrl+P", "Switch model provider"},
            {"Ctrl+T", "Expand / collapse thinking"},
            {"Ctrl+O", "Expand / collapse tool output"},
            {"Ctrl+U", "Clear input"},
            {"Ctrl+L", "Redraw screen"},
            {"F1", "Open / close help"},
            {"F2 / F3", "Scale layout up / down (F4 resets to auto)"},
            {"Ctrl+Q", "Quit"},
            {"", "Slash commands: /help  /clear  /new  /model <id>  /settings  /diag  /exit"},
            {"", "Environment: ZONCISE_PROVIDER, ZONCISE_API_KEY, ZONCISE_MODEL"},
            {"", "ZONCISE_UI_SCALE=auto|1.0, ZONCISE_THEME=dark|light, ZONCISE_ASCII=1"},
            {"", "Stats: ZONCISE_CONTEXT_WINDOW=<tokens> sets the context window size (default 128000); ZONCISE_TOOL_TIMEOUT=<seconds> sets the tool timeout (default 120)."},
            {"", "Layout follows terminal columns. For larger text use terminal zoom or a larger Linux console font."},
            {"", "If Chinese text shows as boxes or blanks, use a UTF-8 terminal with a CJK-capable font (the default Linux console font has no CJK glyphs)."},
            {"", "Diagnostics: ZONCISE_DEBUG=1 ./build/main prints locale, TERM, grid size and layout scale to stderr."},
            {"", "The API key lives in process memory only and is never written to disk."},
        };
    }
    return l;
}

//============ makeL10n()-(END) ============


} // namespace tui
