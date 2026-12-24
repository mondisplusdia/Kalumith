/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 tui 模块的 ncurses 界面实现，包含：

    绘制工具            drawRunsAt / drawTextAt / drawBox
    布局与缩放           currentMetrics / gridScale / scaledWidth
    主循环              App::run()
    事件处理            App::handleKey / handleChatKey / handleSetupKey
    终端的会话与命令      App::submitInput / clearSession

========================================================
*/


//============ include-(START) ============

//--------系统区--------
#include <langinfo.h>
#include <unistd.h>

//--------工具区--------
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

//--------引用区--------
#include "tui.hpp"
#include "../agent/agent.hpp"
#include "curses_wide.hpp"
#include "theme.hpp"
#include "ui_text.hpp"
#include "../session/session.hpp"

//============ include-(END) ============


namespace tui {
namespace {

using agent::Agent;
using agent::AgentShared;
using agent::AgentStatus;
using agent::ChatEntry;
using agent::EntryKind;
using agent::ProviderConfig;

constexpr const char* kBrand = "Zoncise-Harness";
constexpr size_t kMaxInputLength = 20000;
constexpr size_t kMaxFieldLength = 4096;
constexpr int kPasteBegin = 512;
constexpr int kPasteEnd = 513;


//============ Metrics-(START) ============

/*
    Metrics说明：
    1.界面度量：终端行列数、边距、内容区位置/宽度、compact/wide 标志、头尾高度与布局缩放
*/
struct Metrics {
    int rows = 0;
    int cols = 0;
    int margin = 0;
    int contentX = 0;
    int contentW = 0;
    int sidebarX = 0;
    int sidebarW = 0;
    bool compact = false;
    bool wide = false;
    int headerH = 0;
    int footerH = 0;
    float scale = 1.0f;
};

//============ Metrics-(END) ============
//============ ChatLayout-(START) ============

/*
    ChatLayout说明：
    1.聊天界面布局：输入框与聊天记录区的坐标/尺寸、可见行数和光标可视位置
*/
struct ChatLayout {
    int inputX = 0;
    int inputY = 0;
    int inputW = 0;
    int inputH = 0;
    int inputInnerW = 0;
    int inputVisibleLines = 0;
    int inputViewStart = 0;
    int transcriptX = 0;
    int transcriptY = 0;
    int transcriptW = 0;
    int transcriptH = 0;
    int statsY = 0;
    int statsH = 0;
    int cursorVisualLine = 0;
    int cursorVisualCol = 0;
    InputWrap inputWrap;
};

//============ ChatLayout-(END) ============
//============ lowerCopy()-(START) ============

/*
    lowerCopy()说明：
    1.把字符串转为 ASCII 小写，便于不区分大小写比较
*/
std::string lowerCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

//============ lowerCopy()-(END) ============


//============ toU32()-(START) ============

/*
    toU32()说明：
    1.把 UTF-8 字符串解码为 u32string（按码点保存）
*/
std::u32string toU32(const std::string& text) {
    const std::vector<char32_t> cps = decodeUtf8(text);
    return std::u32string(cps.begin(), cps.end());
}

//============ toU32()-(END) ============


//============ toUtf8()-(START) ============

/*
    toUtf8()说明：
    1.把 u32string 编码为 UTF-8 字符串
*/
std::string toUtf8(const std::u32string& text) {
    return encodeUtf8(text);
}

//============ toUtf8()-(END) ============


//============ trimU32()-(START) ============

/*
    trimU32()说明：
    1.去掉 u32string 首尾的空白字符，用于配置字段校验
*/
std::u32string trimU32(const std::u32string& text) {
    auto isSpace = [](char32_t cp) {
        return cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r';
    };
    size_t start = 0;
    size_t end = text.size();
    while (start < end && isSpace(text[start])) ++start;
    while (end > start && isSpace(text[end - 1])) --end;
    return text.substr(start, end - start);
}

//============ trimU32()-(END) ============


//============ toWide()-(START) ============

/*
    toWide()说明：
    1.把 UTF-8 字符串解码为 wstring，供 ncurses 宽字符输出使用
*/
std::wstring toWide(const std::string& text) {
    const std::vector<char32_t> cps = decodeUtf8(text);
    std::wstring out;
    out.reserve(cps.size());
    for (char32_t cp : cps) out.push_back(static_cast<wchar_t>(cp));
    return out;
}

//============ toWide()-(END) ============


//============ drawRunsAt()-(START) ============

/*
    drawRunsAt()说明：
    1.在 (y,x) 处按样式绘制 StyledLine，限制最大宽度不越过屏幕；返回实际绘制宽度
*/
int drawRunsAt(int y, int x, const StyledLine& line, int maxWidth) {
    if (y < 0 || y >= LINES || x < 0 || x >= COLS || maxWidth <= 0) return 0;
    const int limitX = std::min(x + maxWidth, COLS);
    int curX = x;
    int drawn = 0;
    for (const auto& run : line) {
        if (curX >= limitX) break;
        std::string clipped;
        int used = 0;
        for (char32_t cp : decodeUtf8(run.text)) {
            const int w = charWidth(cp);
            if (w == 0) {
                clipped += encodeUtf8(cp);
                continue;
            }
            if (curX + used + w > limitX) break;
            clipped += encodeUtf8(cp);
            used += w;
        }
        if (!clipped.empty()) {
            const std::wstring wide = toWide(clipped);
            wattrset(stdscr, run.attr);
            wmove(stdscr, y, curX);
            waddnwstr(stdscr, wide.c_str(), static_cast<int>(wide.size()));
            curX += used;
            drawn += used;
        }
    }
    wattrset(stdscr, A_NORMAL);
    return drawn;
}

//============ drawRunsAt()-(END) ============


//============ drawTextAt()-(START) ============

/*
    drawTextAt()说明：
    1.在 (y,x) 处绘制单样式文本，限制最大宽度
*/
int drawTextAt(int y, int x, const std::string& text, int maxWidth, int attr) {
    return drawRunsAt(y, x, makeRun(text, attr), maxWidth);
}

//============ drawTextAt()-(END) ============


//============ repeatGlyphToWidth()-(START) ============

/*
    repeatGlyphToWidth()说明：
    1.把字形重复拼接至指定显示宽度，不足处补空格
*/
std::string repeatGlyphToWidth(const std::string& glyph, int width) {
    std::string out;
    if (width <= 0 || glyph.empty()) return out;
    const int glyphWidth = std::max(1, textWidth(glyph));
    while (textWidth(out) + glyphWidth <= width) out += glyph;
    const int remaining = width - textWidth(out);
    if (remaining > 0) out.append(static_cast<size_t>(remaining), ' ');
    return out;
}

//============ repeatGlyphToWidth()-(END) ============


//============ fillRect()-(START) ============

/*
    fillRect()说明：
    1.用指定属性填充屏幕矩形区域（空格）
*/
void fillRect(int y, int x, int h, int w, int attr) {
    if (h <= 0 || w <= 0 || x >= COLS || y >= LINES) return;
    const int left = std::max(0, x);
    const int width = std::min(w, COLS - left);
    if (width <= 0) return;
    std::string spaces(static_cast<size_t>(width), ' ');
    for (int i = 0; i < h; ++i) {
        const int row = y + i;
        if (row < 0 || row >= LINES) continue;
        wattrset(stdscr, attr);
        wmove(stdscr, row, left);
        waddnstr(stdscr, spaces.c_str(), width);
    }
    wattrset(stdscr, A_NORMAL);
}

//============ fillRect()-(END) ============


//============ drawHorizontal()-(START) ============

/*
    drawHorizontal()说明：
    1.在指定行绘制一条指定字形的水平分隔
*/
void drawHorizontal(int y, int x, int width, const std::string& glyph, int attr) {
    if (width <= 0) return;
    drawTextAt(y, x, repeatGlyphToWidth(glyph, width), width, attr);
}

//============ drawHorizontal()-(END) ============


void drawCenteredText(int y, int x0, int width, const std::string& text, int attr,
                      const std::string& ellipsis) {
    if (width <= 0) return;
    std::string shown = text;
    if (textWidth(shown) > width) shown = truncateUtf8(shown, width, ellipsis);
    const int tw = textWidth(shown);
    const int x = x0 + std::max(0, (width - tw) / 2);
    drawTextAt(y, x, shown, std::max(0, x0 + width - x), attr);
}


//============ drawCenteredLine()-(START) ============

/*
    drawCenteredLine()说明：
    1.把 StyledLine 在 [x0, x0+width) 内水平居中绘制，超宽则左对齐
*/
void drawCenteredLine(int y, int x0, int width, const StyledLine& line) {
    if (width <= 0) return;
    const int lw = lineWidth(line);
    if (lw <= width) {
        drawRunsAt(y, x0 + (width - lw) / 2, line, width);
    } else {
        drawRunsAt(y, x0, line, width);
    }
}

//============ drawCenteredLine()-(END) ============


void drawRightText(int y, int xRight, int minX, const std::string& text, int attr,
                   const std::string& ellipsis) {
    const int maxW = std::max(0, xRight - minX);
    if (maxW <= 0) return;
    std::string shown = text;
    if (textWidth(shown) > maxW) shown = truncateUtf8(shown, maxW, ellipsis);
    const int tw = textWidth(shown);
    drawTextAt(y, xRight - tw, shown, tw, attr);
}

void drawBox(int y, int x, int h, int w, const std::string& title, int titleAttr,
             int borderAttr, const Theme& theme) {
    if (h < 2 || w < 2) return;
    const int inner = w - 2;
    std::string top = theme.tl + repeatGlyphToWidth(theme.hline, inner) + theme.tr;
    drawTextAt(y, x, top, w, borderAttr);
    std::string bottom = theme.bl + repeatGlyphToWidth(theme.hline, inner) + theme.br;
    drawTextAt(y + h - 1, x, bottom, w, borderAttr);
    for (int row = y + 1; row < y + h - 1; ++row) {
        drawTextAt(row, x, theme.vline, 1, borderAttr);
        if (w > 1) drawTextAt(row, x + w - 1, theme.vline, 1, borderAttr);
    }
    if (!title.empty() && w > 6) {
        std::string label = " " + title + " ";
        if (textWidth(label) > w - 4) label = truncateUtf8(label, w - 4, theme.ellipsis);
        drawTextAt(y, x + 2, label, w - 4, titleAttr);
    }
}

// Terminal zoom changes the grid. Size the layout from the space actually
// available, without applying the desktop scale a second time.


//============ gridScale()-(START) ============

/*
    gridScale()说明：
    1.根据终端列数计算布局自动缩放系数（1.0~3.0），随终端缩放变化
*/
float gridScale(int cols) {
    return std::clamp(cols / 136.0f, 1.0f, 3.0f);
}

//============ gridScale()-(END) ============


//============ scaledWidth()-(START) ============

/*
    scaledWidth()说明：
    1.把基准宽度按缩放系数放大，并限制在 available 内
*/
int scaledWidth(int base, float scale, int available) {
    return std::min(available, static_cast<int>(std::lround(base * scale)));
}

//============ scaledWidth()-(END) ============


//============ codesetIsUtf8()-(START) ============

/*
    codesetIsUtf8()说明：
    1.判断字符集是否为 UTF-8（大小写不敏感）
*/
bool codesetIsUtf8(const char* codeset) {
    if (!codeset) return false;
    const std::string value = lowerCopy(codeset);
    return value == "utf-8" || value == "utf8";
}

//============ codesetIsUtf8()-(END) ============


//============ codesetIsAscii()-(START) ============

/*
    codesetIsAscii()说明：
    1.判断字符集是否为 ASCII/C 字符集
*/
bool codesetIsAscii(const char* codeset) {
    if (!codeset) return true;
    const std::string value = lowerCopy(codeset);
    return value == "ansi_x3.4-1968" || value == "us-ascii" || value == "ascii" ||
           value == "646";
}

//============ codesetIsAscii()-(END) ============


// Prefer the user's own locale. If the environment only resolves to the "C"
// locale (or the configured locale is missing), fall back to a UTF-8 locale so
// Chinese text and CJK width calculations work in common terminal setups.


//============ ensureUtf8Locale()-(START) ============

/*
    ensureUtf8Locale()说明：
    1.如果当前 locale 不是 UTF-8 且不是显式指定的旧编码，则尝试切换到可用的 UTF-8 locale
*/
void ensureUtf8Locale() {
    const char* codeset = nl_langinfo(CODESET);
    if (codesetIsUtf8(codeset)) return;

    const char* applied = std::setlocale(LC_ALL, "");
    codeset = nl_langinfo(CODESET);
    if (codesetIsUtf8(codeset)) return;
    // Respect an explicitly configured legacy encoding (for example GBK).
    if (applied && !codesetIsAscii(codeset)) return;

    static const char* candidates[] = {
        "C.UTF-8", "C.utf8", "en_US.UTF-8", "en_US.utf8",
        "zh_CN.UTF-8", "zh_CN.utf8", nullptr
    };
    for (const char* candidate : candidates) {
        if (!candidate) break;
        if (std::setlocale(LC_CTYPE, candidate) &&
            codesetIsUtf8(nl_langinfo(CODESET))) {
            return;
        }
    }
}

//============ ensureUtf8Locale()-(END) ============


//============ editInsert()-(START) ============

/*
    editInsert()说明：
    1.在光标处插入一个码点（不超过 maxLength，且忽略控制字符）
*/
void editInsert(std::u32string& text, size_t& cursor, char32_t cp, size_t maxLength) {
    if (text.size() >= maxLength) return;
    if (cp < 0x20 && cp != U'\n') return;
    text.insert(text.begin() + static_cast<long>(cursor), cp);
    ++cursor;
}

//============ editInsert()-(END) ============


//============ editBackspace()-(START) ============

/*
    editBackspace()说明：
    1.删除光标前一个字符并左移光标
*/
void editBackspace(std::u32string& text, size_t& cursor) {
    if (cursor == 0) return;
    text.erase(cursor - 1, 1);
    --cursor;
}

//============ editBackspace()-(END) ============


//============ editDelete()-(START) ============

/*
    editDelete()说明：
    1.删除光标处字符
*/
void editDelete(std::u32string& text, size_t& cursor) {
    if (cursor >= text.size()) return;
    text.erase(cursor, 1);
}

//============ editDelete()-(END) ============


//============ editLeft()-(START) ============

/*
    editLeft()说明：
    1.光标左移一格
*/
void editLeft(std::u32string&, size_t& cursor) {
    if (cursor > 0) --cursor;
}

//============ editLeft()-(END) ============


//============ editRight()-(START) ============

/*
    editRight()说明：
    1.光标右移一格
*/
void editRight(const std::u32string& text, size_t& cursor) {
    if (cursor < text.size()) ++cursor;
}

//============ editRight()-(END) ============


//============ editHome()-(START) ============

/*
    editHome()说明：
    1.光标移动到当前行首
*/
void editHome(const std::u32string& text, size_t& cursor) {
    if (cursor == 0) return;
    const size_t nl = text.rfind(U'\n', cursor - 1);
    cursor = (nl == std::u32string::npos) ? 0 : nl + 1;
}

//============ editHome()-(END) ============


//============ editEnd()-(START) ============

/*
    editEnd()说明：
    1.光标移动到当前行尾
*/
void editEnd(const std::u32string& text, size_t& cursor) {
    const size_t nl = text.find(U'\n', cursor);
    cursor = (nl == std::u32string::npos) ? text.size() : nl;
}

//============ editEnd()-(END) ============


//============ editClear()-(START) ============

/*
    editClear()说明：
    1.清空全部输入并归零光标
*/
void editClear(std::u32string& text, size_t& cursor) {
    text.clear();
    cursor = 0;
}

//============ editClear()-(END) ============


//============ editDeleteToLineEnd()-(START) ============

/*
    editDeleteToLineEnd()说明：
    1.删除光标到行尾的内容
*/
void editDeleteToLineEnd(std::u32string& text, size_t& cursor) {
    const size_t nl = text.find(U'\n', cursor);
    const size_t end = (nl == std::u32string::npos) ? text.size() : nl;
    if (end > cursor) text.erase(cursor, end - cursor);
}

//============ editDeleteToLineEnd()-(END) ============


//============ editDeleteWordBack()-(START) ============

/*
    editDeleteWordBack()说明：
    1.删除光标前一个单词
*/
void editDeleteWordBack(std::u32string& text, size_t& cursor) {
    if (cursor == 0) return;
    size_t start = cursor;
    while (start > 0 && (text[start - 1] == U' ' || text[start - 1] == U'\t')) --start;
    while (start > 0 && text[start - 1] != U' ' && text[start - 1] != U'\t' &&
           text[start - 1] != U'\n') {
        --start;
    }
    text.erase(start, cursor - start);
    cursor = start;
}

//============ editDeleteWordBack()-(END) ============


void computeFieldWindow(const std::u32string& text, size_t cursor, int width, size_t& start,
                        int& cursorCol) {
    start = 0;
    cursorCol = 0;
    if (width < 1) width = 1;
    if (cursor > text.size()) cursor = text.size();
    auto rangeWidth = [&](size_t from, size_t to) {
        int total = 0;
        for (size_t i = from; i < to; ++i) total += charWidth(text[i]);
        return total;
    };
    int prefixWidth = rangeWidth(0, cursor);
    while (prefixWidth > width - 1 && start < cursor) {
        prefixWidth -= charWidth(text[start]);
        ++start;
    }
    cursorCol = rangeWidth(start, cursor);
    while (cursorCol > width - 1 && start < cursor) {
        cursorCol -= charWidth(text[start]);
        ++start;
    }
}


//============ FieldDisplay-(START) ============

/*
    FieldDisplay说明：
    1.配置界面输入框的显示状态：显示文本、光标位置、是否为占位提示
*/
struct FieldDisplay {
    std::u32string text;
    size_t cursor = 0;
    bool placeholder = false;
};

//============ FieldDisplay-(END) ============
FieldDisplay makeFieldDisplay(const std::u32string& value, size_t cursor, bool masked,
                              char32_t maskCodepoint, const std::string& hint) {
    FieldDisplay display;
    if (value.empty()) {
        display.text = toU32(hint);
        display.cursor = 0;
        display.placeholder = true;
    } else if (masked) {
        display.text.assign(value.size(), maskCodepoint);
        display.cursor = std::min(cursor, value.size());
    } else {
        display.text = value;
        display.cursor = std::min(cursor, value.size());
    }
    return display;
}


//============ CursesGuard-(START) ============

/*
    CursesGuard说明：
    1.RAII 守卫：析构时关闭 bracketed paste、恢复光标并调用 endwin()
*/
struct CursesGuard {
    ~CursesGuard() {
        static const char disablePaste[] = "\033[?2004l";
        (void)!write(STDOUT_FILENO, disablePaste, sizeof(disablePaste) - 1);
        curs_set(1);
        endwin();
    }
};

//============ CursesGuard-(END) ============
} // namespace


//============ App-(START) ============

/*
    App说明：
    1.TUI 应用主体：持有界面状态、主题、本地化与 Agent，负责绘制、事件分发和会话操作
*/
class App {
public:
    App(Requests& request, const std::string& system_prompt);
    int run();

private:
    enum class Screen {
        Setup,
        Chat
    };

    // Setup and utilities.
    void configureScaleFromEnv();
    float effectiveScale() const;
    Metrics currentMetrics(int rows, int cols) const;
    void rebuildEntriesFromRequest();
    void refreshSetupFieldsFromConfig();
    void setNotice(std::string text, bool error = false);
    bool noticeActive() const;
    void setPendingCursor(int y, int x);
    void clearPendingCursor();

    // Drawing.
    void draw();
    void drawTooSmall(int rows, int cols);
    void drawChat(const Metrics& m);
    void drawSetup(const Metrics& m);
    void drawHelp(const Metrics& m);
    void drawHeader(const Metrics& m, bool busy);
    void drawSidebar(const Metrics& m);
    void drawStats(const Metrics& m, const ChatLayout& layout);
    void drawFooter(const Metrics& m,
                    const std::vector<std::pair<std::string, std::string>>& hints);
    ChatLayout computeChatLayout(const Metrics& m);
    void drawTranscript(const Metrics& m, const ChatLayout& layout);
    void drawWelcome(const Metrics& m, int y, int x, int w, int h);
    void drawComposer(const Metrics& m, const ChatLayout& layout, bool busy);
    void ensureTranscriptCache(int width, bool compact, int gap);
    void rebuildTranscript(const std::vector<ChatEntry>& entries, int width, bool compact,
                           int gap);
    void appendEntryLines(const ChatEntry& entry, int width, bool compact,
                          std::vector<StyledLine>& out);
    void drawFieldBox(int y, int x, int w, const std::string& label,
                      const std::u32string& value, size_t cursor, bool focused, bool masked,
                      const std::string& hint);
    void drawFieldInline(int y, int x, int w, int labelWidth, const std::string& label,
                         const std::u32string& value, size_t cursor, bool focused, bool masked,
                         const std::string& hint);
    std::vector<StyledLine> buildHelpLines(int width) const;

    // Input.
    void handleKey(int rc, wint_t ch);
    void handleResize();
    void handleChatKey(int key, wint_t ch, bool isKey);
    void handleSetupKey(int key, wint_t ch, bool isKey);
    void handleHelpKey(int key, wint_t ch, bool isKey);
    void handleSidebarKey(int key, wint_t ch, bool isKey);
    void handleCtrlC();
    void requestCancel();
    void submitInput();
    void handleCommand(const std::string& trimmed);
    void openSettings();
    void tryStartSetup();
    void leaveSetup();
    void clearSession();
    void refreshSessions(bool preferCurrent = true, int preferredIndex = -1);
    void openSession(const std::string& path);
    void newSession();
    void resetStats();
    void toggleHelp();
    void changeZoom(float delta);
    void resetZoom();
    void historyUp();
    void historyDown();
    void scrollPage(int direction);
    void fieldFocusMove(int delta);
    void setupEnter();
    char32_t maskCodepoint() const;

    Requests& req_;
    std::string system_prompt_;
    AgentShared shared_;
    Agent agent_;
    L10n l10n_;
    Theme theme_;

    Screen screen_ = Screen::Chat;
    bool settingsFromChat_ = false;

    ProviderConfig config_;
    std::array<std::u32string, 3> fields_;
    std::array<size_t, 3> fieldCursor_{{0, 0, 0}};
    int focus_ = 0;
    bool revealKey_ = false;
    std::string setupError_;

    std::u32string input_;
    size_t inputCursor_ = 0;
    int inputViewStart_ = 0;
    std::vector<std::u32string> history_;
    int historyPos_ = -1;
    std::u32string draft_;

    bool autoFollow_ = true;
    int scrollTop_ = 0;
    bool showThinking_ = false;
    bool expandTools_ = false;
    bool helpOpen_ = false;
    int helpScroll_ = 0;
    int helpMaxScroll_ = 0;

    bool manualScale_ = false;
    float manualScaleValue_ = 1.0f;

    std::string notice_;
    bool noticeError_ = false;
    std::chrono::steady_clock::time_point noticeUntil_{};

    bool cacheValid_ = false;
    uint64_t cacheVersion_ = 0;
    int cacheWidth_ = -1;
    bool cacheCompact_ = false;
    int cacheGap_ = -1;
    bool cacheShowThinking_ = false;
    bool cacheExpandTools_ = false;
    std::vector<StyledLine> transcript_;

    int lastTranscriptH_ = 0;
    int lastTotalLines_ = 0;
    int lastMaxScroll_ = 0;

    bool cancelPending_ = false;
    bool wasBusy_ = false;
    bool quit_ = false;
    bool pasteMode_ = false;
    std::chrono::steady_clock::time_point lastCtrlC_{};
    bool cancelArmed_ = false;
    std::chrono::steady_clock::time_point cancelArmedAt_{};

    std::vector<SessionInfo> sessions_;
    int sidebarSel_ = 0;
    int sidebarScroll_ = 0;
    bool sidebarOpen_ = false;
    bool sidebarFocused_ = false;
    bool sidebarExpanded_ = false;
    bool deleteArmed_ = false;
    std::string deleteArmedPath_;
    std::chrono::steady_clock::time_point deleteArmedAt_{};
    uint64_t contextWindow_ = 128000;

    int pendingCursorY_ = -1;
    int pendingCursorX_ = -1;
    bool hasPendingCursor_ = false;
};

//============ App-(END) ============


;

App::App(Requests& request, const std::string& system_prompt)
    : req_(request),
      system_prompt_(system_prompt),
      shared_(),
      agent_(shared_),
      l10n_(),
      theme_() {
    shared_.req = &req_;

    auto env = [](const char* name) -> std::string {
        const char* value = std::getenv(name);
        return value ? trimWhitespace(value) : std::string();
    };
    config_.provider = env("ZONCISE_PROVIDER");
    config_.api_key = env("ZONCISE_API_KEY");
    config_.model = env("ZONCISE_MODEL");

    fields_[0] = toU32(config_.provider);
    fields_[1] = toU32(config_.api_key);
    fields_[2] = toU32(config_.model);
    for (int i = 0; i < 3; ++i) fieldCursor_[i] = fields_[i].size();

    const bool complete = !config_.provider.empty() && !config_.api_key.empty() &&
                          !config_.model.empty();
    if (complete) {
        screen_ = Screen::Chat;
    } else {
        screen_ = Screen::Setup;
        settingsFromChat_ = false;
        focus_ = 0;
        for (int i = 0; i < 3; ++i) {
            if (fields_[i].empty()) {
                focus_ = i;
                break;
            }
        }
    }

    if (const char* value = std::getenv("ZONCISE_CONTEXT_WINDOW")) {
        char* end = nullptr;
        const unsigned long long parsed = std::strtoull(value, &end, 10);
        if (end && end != value && parsed > 0) {
            contextWindow_ = static_cast<uint64_t>(parsed);
        }
    }

    rebuildEntriesFromRequest();
}


//============ App::configureScaleFromEnv()-(START) ============

/*
    App::configureScaleFromEnv()说明：
    1.读取 ZONCISE_UI_SCALE 环境变量，若为 auto 之外的有效数字则启用手动缩放
*/
void App::configureScaleFromEnv() {
    manualScale_ = false;
    if (const char* value = std::getenv("ZONCISE_UI_SCALE")) {
        const std::string trimmed = trimWhitespace(value);
        if (!trimmed.empty() && lowerCopy(trimmed) != "auto") {
            char* end = nullptr;
            const float scale = std::strtof(trimmed.c_str(), &end);
            if (end && end != trimmed.c_str() && std::isfinite(scale) && scale > 0.0f) {
                manualScale_ = true;
                manualScaleValue_ = std::clamp(scale, 0.5f, 3.0f);
            }
        }
    }
}

//============ App::configureScaleFromEnv()-(END) ============


//============ App::effectiveScale()-(START) ============

/*
    App::effectiveScale()说明：
    1.返回当前布局缩放系数（手动优先，否则由 gridScale 按终端列数计算）
*/
float App::effectiveScale() const {
    return manualScale_ ? manualScaleValue_ : gridScale(getmaxx(stdscr));
}

//============ App::effectiveScale()-(END) ============


//============ App::currentMetrics()-(START) ============

/*
    App::currentMetrics()说明：
    1.根据终端行列数与缩放系数计算边距、内容区宽度、compact/wide 标志、头尾高度
*/
Metrics App::currentMetrics(int rows, int cols) const {
    Metrics m;
    m.rows = rows;
    m.cols = cols;
    m.scale = effectiveScale();
    m.compact = (cols < 64 || rows < 18);
    m.wide = (cols >= 100 && rows >= 24);

    int sidebarW = 0;
    if (screen_ == Screen::Chat && sidebarOpen_ && cols >= 80) {
        sidebarW = std::clamp(cols / 4, 26, 36);
    }
    m.sidebarX = 0;
    m.sidebarW = sidebarW;

    const int remainingCols = cols - (sidebarW > 0 ? sidebarW + 1 : 0);
    int margin = remainingCols >= 100 ? 4 : remainingCols >= 70 ? 2 : remainingCols >= 40 ? 1 : 0;
    if (remainingCols - 2 * margin < 20) margin = 0;
    m.margin = margin;

    const int available = std::max(1, remainingCols - 2 * margin);
    m.contentW = scaledWidth(120, m.scale, available);
    const int areaX = (sidebarW > 0 ? sidebarW + 1 : 0) + margin;
    m.contentX = areaX + std::max(0, (available - m.contentW) / 2);
    m.headerH = (rows >= 8) ? 2 : 1;
    m.footerH = (rows >= 6) ? 1 : 0;
    return m;
}

//============ App::currentMetrics()-(END) ============


//============ App::rebuildEntriesFromRequest()-(START) ============

/*
    App::rebuildEntriesFromRequest()说明：
    1.把会话中的消息重建为界面聊天条目，并按 tool_call_id 关联工具调用与工具结果
*/
void App::rebuildEntriesFromRequest() {
    agent::rebuildEntriesFromRequest(req_, shared_);
}

//============ App::rebuildEntriesFromRequest()-(END) ============


//============ App::refreshSetupFieldsFromConfig()-(START) ============

/*
    App::refreshSetupFieldsFromConfig()说明：
    1.把配置写入设置界面的三个输入字段并重置光标位置
*/
void App::refreshSetupFieldsFromConfig() {
    fields_[0] = toU32(config_.provider);
    fields_[1] = toU32(config_.api_key);
    fields_[2] = toU32(config_.model);
    for (int i = 0; i < 3; ++i) fieldCursor_[i] = fields_[i].size();
}

//============ App::refreshSetupFieldsFromConfig()-(END) ============


//============ App::setNotice()-(START) ============

/*
    App::setNotice()说明：
    1.显示一条状态提示（错误或普通），4 秒后自动消失
*/
void App::setNotice(std::string text, bool error) {
    notice_ = std::move(text);
    noticeError_ = error;
    noticeUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
}

//============ App::setNotice()-(END) ============


//============ App::noticeActive()-(START) ============

/*
    App::noticeActive()说明：
    1.判断当前提示是否仍处于显示期内
*/
bool App::noticeActive() const {
    return !notice_.empty() && std::chrono::steady_clock::now() < noticeUntil_;
}

//============ App::noticeActive()-(END) ============


//============ App::setPendingCursor()-(START) ============

/*
    App::setPendingCursor()说明：
    1.记录下一帧需要放置终端光标的位置
*/
void App::setPendingCursor(int y, int x) {
    pendingCursorY_ = y;
    pendingCursorX_ = x;
    hasPendingCursor_ = true;
}

//============ App::setPendingCursor()-(END) ============


//============ App::clearPendingCursor()-(START) ============

/*
    App::clearPendingCursor()说明：
    1.清除下一帧光标位置记录
*/
void App::clearPendingCursor() {
    hasPendingCursor_ = false;
    pendingCursorY_ = -1;
    pendingCursorX_ = -1;
}

//============ App::clearPendingCursor()-(END) ============


//============ App::run()-(START) ============

/*
    App::run()说明：
    1.运行主循环：初始化 ncurses、绘制界面并处理按键事件，直到退出
*/
int App::run() {
    ensureUtf8Locale();
    l10n_ = makeL10n();
    if (codesetIsAscii(nl_langinfo(CODESET))) {
        setNotice(l10n_.localeEncodingWarning, true);
    }

    if (!initscr()) {
        std::cerr << "Failed to initialize ncurses." << std::endl;
        return 1;
    }
    CursesGuard guard;

    raw();
    noecho();
    nonl();
    keypad(stdscr, TRUE);
    define_key("\033[200~", kPasteBegin);
    define_key("\033[201~", kPasteEnd);
    set_escdelay(25);
    curs_set(1);
    theme_.init();
    configureScaleFromEnv();
    sidebarOpen_ = getmaxx(stdscr) >= 100;
    refreshSessions();
    if (std::getenv("ZONCISE_DEBUG")) {
        std::cerr << "[zoncise] grid=" << getmaxx(stdscr) << "x" << getmaxy(stdscr)
                  << " layout=" << effectiveScale()
                  << (manualScale_ ? " manual" : " auto") << std::endl;
    }
    const char* term = std::getenv("TERM");
    if (term && std::strcmp(term, "linux") == 0) {
        setNotice(l10n_.consoleCjkWarning, true);
    }

    // Bracketed paste lets multiline input stay in the composer instead of
    // submitting at the first pasted newline.
    static const char enablePaste[] = "\033[?2004h";
    (void)!write(STDOUT_FILENO, enablePaste, sizeof(enablePaste) - 1);

    while (!quit_) {
        agent_.reap();

        const bool nowBusy = agent_.busy();
        if (wasBusy_ && !nowBusy) {
            cancelArmed_ = false;
            if (cancelPending_) {
                cancelPending_ = false;
                setNotice(l10n_.cancelled);
            }
            refreshSessions();
        }
        wasBusy_ = nowBusy;
        if (cancelPending_) agent_.nudgeCancel();

        draw();
        wtimeout(stdscr, (nowBusy || cancelPending_) ? 40 : 120);

        wint_t ch = 0;
        const int rc = get_wch(&ch);
        if (rc == ERR) continue;
        handleKey(rc, ch);
    }

    agent_.shutdown();
    return 0;
}

//============ App::run()-(END) ============


//============ App::handleResize()-(START) ============

/*
    App::handleResize()说明：
    1.终端窗口变化时清空缓存并要求全屏重绘
*/
void App::handleResize() {
    cacheValid_ = false;
    clearok(stdscr, TRUE);
}

//============ App::handleResize()-(END) ============


//============ App::draw()-(START) ============

/*
    App::draw()说明：
    1.绘制当前屏幕（设置界面或聊天界面），终端过小时绘制“太小”提示
*/
void App::draw() {
    if (!notice_.empty() && !noticeActive()) {
        notice_.clear();
    }

    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    werase(stdscr);
    wattrset(stdscr, A_NORMAL);
    clearPendingCursor();

    if (rows < 8 || cols < 30) {
        drawTooSmall(rows, cols);
        curs_set(0);
        wnoutrefresh(stdscr);
        doupdate();
        return;
    }

    const Metrics m = currentMetrics(rows, cols);
    if (m.sidebarW <= 0) {
        sidebarFocused_ = false;
    }
    if (screen_ == Screen::Setup) {
        drawSetup(m);
    } else {
        drawChat(m);
    }
    if (sidebarFocused_) {
        clearPendingCursor();
    }
    if (helpOpen_) {
        drawHelp(m);
        clearPendingCursor();
    }

    if (hasPendingCursor_ && pendingCursorY_ >= 0 && pendingCursorY_ < rows &&
        pendingCursorX_ >= 0 && pendingCursorX_ < cols) {
        curs_set(1);
        wmove(stdscr, pendingCursorY_, pendingCursorX_);
    } else {
        curs_set(0);
    }
    wnoutrefresh(stdscr);
    doupdate();
}

//============ App::draw()-(END) ============


//============ App::drawTooSmall()-(START) ============

/*
    App::drawTooSmall()说明：
    1.在终端过小时绘制提示信息
*/
void App::drawTooSmall(int rows, int cols) {
    const int y = std::max(0, rows / 2 - 1);
    drawCenteredText(y, 0, cols, l10n_.terminalTooSmall, theme_.attrError, theme_.ellipsis);
    drawCenteredText(y + 1, 0, cols, l10n_.needAtLeast, theme_.attrMuted, theme_.ellipsis);
}

//============ App::drawTooSmall()-(END) ============


//============ App::drawChat()-(START) ============

/*
    App::drawChat()说明：
    1.绘制聊天界面：头部、聊天记录区、输入框与底部提示
*/
void App::drawChat(const Metrics& m) {
    const bool busy = agent_.busy();
    const int gap = m.compact ? 0 : (m.scale >= 1.75f ? 3 : (m.scale >= 1.25f ? 2 : 1));
    ensureTranscriptCache(m.contentW, m.compact, gap);
    const ChatLayout layout = computeChatLayout(m);

    drawHeader(m, busy);
    if (m.sidebarW > 0) drawSidebar(m);
    drawTranscript(m, layout);
    if (layout.statsH > 0) drawStats(m, layout);

    std::vector<std::pair<std::string, std::string>> hints = l10n_.chatHints;
    if (sidebarFocused_) {
        hints = l10n_.sidebarHints;
    } else if (busy) {
        auto it = std::find_if(hints.begin(), hints.end(), [](const auto& item) {
            return item.first == "Esc";
        });
        if (it != hints.end()) {
            auto esc = *it;
            hints.erase(it);
            hints.insert(hints.begin(), esc);
        }
    } else {
        hints.erase(std::remove_if(hints.begin(), hints.end(), [](const auto& item) {
                        return item.first == "Esc";
                    }),
                    hints.end());
    }
    drawFooter(m, hints);
    drawComposer(m, layout, busy);
}

//============ App::drawChat()-(END) ============


//============ App::computeChatLayout()-(START) ============

/*
    App::computeChatLayout()说明：
    1.计算聊天界面的输入框与聊天记录区布局
*/
ChatLayout App::computeChatLayout(const Metrics& m) {
    ChatLayout layout;
    layout.inputX = m.contentX;
    layout.inputW = m.contentW;
    layout.inputInnerW = std::max(4, m.contentW - 4);
    layout.transcriptX = m.contentX;
    layout.transcriptW = m.contentW;

    layout.inputWrap = wrapInput(input_, layout.inputInnerW);
    const VisualPos cursorPos =
        layout.inputWrap.pos[std::min(inputCursor_, input_.size())];
    layout.cursorVisualLine = cursorPos.line;
    layout.cursorVisualCol = cursorPos.col;
    if (layout.cursorVisualCol >= layout.inputInnerW) {
        ++layout.cursorVisualLine;
        layout.cursorVisualCol = 0;
    }

    const int totalVisual = std::max(static_cast<int>(layout.inputWrap.lines.size()),
                                     layout.cursorVisualLine + 1);
    int maxLines = m.compact ? 3 : 6;
    if (m.rows >= 40) maxLines = m.compact ? 4 : 8;
    maxLines = std::max(1, std::min(maxLines, std::max(1, m.rows / 4)));

    int visible = std::max(1, std::min(totalVisual, maxLines));
    int composerH = visible + 2;
    int statsH = (m.rows >= 10) ? 1 : 0;
    int transcriptH = m.rows - m.headerH - m.footerH - composerH - statsH;
    while (transcriptH < 1 && visible > 1) {
        --visible;
        composerH = visible + 2;
        transcriptH = m.rows - m.headerH - m.footerH - composerH - statsH;
    }
    if (transcriptH < 1 && statsH > 0) {
        statsH = 0;
        transcriptH = m.rows - m.headerH - m.footerH - composerH;
    }

    layout.inputVisibleLines = visible;
    layout.inputH = composerH;
    layout.inputY = m.rows - m.footerH - composerH;
    layout.statsH = statsH;
    layout.statsY = layout.inputY - statsH;
    layout.transcriptY = m.headerH;
    layout.transcriptH = std::max(0, layout.statsY - layout.transcriptY);

    const int maxStart = std::max(0, totalVisual - visible);
    if (inputViewStart_ < 0) inputViewStart_ = 0;
    if (layout.cursorVisualLine < inputViewStart_) inputViewStart_ = layout.cursorVisualLine;
    if (layout.cursorVisualLine >= inputViewStart_ + visible) {
        inputViewStart_ = layout.cursorVisualLine - visible + 1;
    }
    if (inputViewStart_ > maxStart) inputViewStart_ = maxStart;
    if (inputViewStart_ < 0) inputViewStart_ = 0;
    layout.inputViewStart = inputViewStart_;
    return layout;
}

//============ App::computeChatLayout()-(END) ============


//============ App::drawHeader()-(START) ============

/*
    App::drawHeader()说明：
    1.绘制顶部标题栏（品牌、模型、状态与 spinner）
*/
void App::drawHeader(const Metrics& m, bool busy) {
    const int rightLimit = m.cols - m.margin;
    const int leftLimit = m.margin;
    int y = 0;

    AgentStatus status = AgentStatus::Idle;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        status = shared_.status;
    }

    std::string statusText;
    if (busy) {
        statusText = (status == AgentStatus::RunningTool) ? l10n_.toolStatus : l10n_.thinkingStatus;
    } else {
        statusText = l10n_.ready;
    }

    std::string spinner;
    if (busy && !theme_.spinner.empty()) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count();
        spinner = theme_.spinner[static_cast<size_t>((ms / 100) % theme_.spinner.size())];
    } else {
        spinner = theme_.bulletPoint;
    }

    const int statusAttr = busy ? theme_.attrBrand : theme_.attrAssistant;
    StyledLine statusLine;
    appendRun(statusLine, spinner + " ", statusAttr);
    appendRun(statusLine, statusText, statusAttr);

    const std::string pill = std::string(" ") + kBrand + " ";
    const int pillWidth = textWidth(pill);

    StyledLine rightLine = statusLine;
    int rightWidth = lineWidth(rightLine);
    if (m.cols >= 70) {
        StyledLine withModel = statusLine;
        appendRun(withModel, "  " + theme_.separator + "  ", theme_.attrMuted);
        if (!config_.model.empty()) {
            appendRun(withModel, config_.model, theme_.attrMuted);
            appendRun(withModel, "  " + theme_.separator + "  ", theme_.attrMuted);
        }
        appendRun(withModel, l10n_.thinkingLabel + " " + l10n_.notImplemented, theme_.attrMuted);
        const int withModelWidth = lineWidth(withModel);
        if (withModelWidth <= rightLimit - leftLimit - pillWidth - 2) {
            rightLine = std::move(withModel);
            rightWidth = withModelWidth;
        }
    }

    const int rightX = rightLimit - rightWidth;
    if (rightX >= leftLimit + pillWidth + 2) {
        drawTextAt(y, leftLimit, pill, rightX - leftLimit, theme_.attrBrandPill);

        const int versionX = leftLimit + pillWidth + 1;
        const int versionW = textWidth(l10n_.version);
        if (versionX + versionW <= rightX - 1) {
            drawTextAt(y, versionX, l10n_.version, rightX - versionX - 1, theme_.attrMuted);
        }
        drawRunsAt(y, rightX, rightLine, rightLimit - rightX);
    } else {
        drawTextAt(y, leftLimit, pill, std::max(0, rightLimit - leftLimit), theme_.attrBrandPill);
    }

    if (m.headerH >= 2) {
        drawHorizontal(1, m.margin, m.cols - 2 * m.margin, theme_.hline, theme_.attrBorder);
    }
}

//============ App::drawHeader()-(END) ============


void App::drawFooter(const Metrics& m,
                     const std::vector<std::pair<std::string, std::string>>& hints) {
    if (m.footerH <= 0) return;
    const int row = m.rows - 1;
    const int leftLimit = m.margin;
    const int rightLimit = m.cols - m.margin;

    std::string right;
    if (m.cols >= 60) {
        right = l10n_.zoomNotice(effectiveScale());
    }
    if (noticeActive() && !right.empty() && notice_ == right) {
        right.clear();
    }
    const int rightW = textWidth(right);
    const int leftW = std::max(0, rightLimit - leftLimit - rightW - 2);

    if (noticeActive()) {
        std::string shown = notice_;
        if (textWidth(shown) > leftW) shown = truncateUtf8(shown, leftW, theme_.ellipsis);
        drawTextAt(row, leftLimit, shown, leftW,
                   noticeError_ ? theme_.attrError : theme_.attrInfo);
    } else {
        std::string left;
        for (const auto& hint : hints) {
            const std::string piece = hint.first + " " + hint.second;
            const std::string candidate =
                left.empty() ? piece : left + " " + theme_.separator + " " + piece;
            if (textWidth(candidate) > leftW) break;
            left = candidate;
        }
        drawTextAt(row, leftLimit, left, leftW, theme_.attrMuted);
    }

    if (!right.empty() && rightW <= rightLimit - leftLimit) {
        drawRightText(row, rightLimit, leftLimit, right, theme_.attrMuted, theme_.ellipsis);
    }
}


//============ App::drawSidebar()-(START) ============

/*
    App::drawSidebar()说明：
    1.绘制左侧会话栏：会话标题、相对时间与“展开其余 N 个会话”
    2.调用方式：drawChat 在终端足够宽且侧栏打开时调用
*/
void App::drawSidebar(const Metrics& m) {
    if (m.sidebarW <= 0) return;
    const int x = m.sidebarX;
    const int w = m.sidebarW;
    const int y0 = m.headerH;
    const int panelH = m.rows - m.headerH - m.footerH;
    if (panelH < 4 || w < 12) return;

    for (int i = 0; i < panelH; ++i) {
        drawTextAt(y0 + i, x + w - 1, theme_.vline, 1, theme_.attrBorder);
    }
    drawTextAt(y0, x + 1, l10n_.sessionsTitle, w - 2,
               sidebarFocused_ ? theme_.attrBrand : theme_.attrMuted);
    drawHorizontal(y0 + 1, x + 1, w - 2, theme_.hline, theme_.attrBorder);

    const int listY = y0 + 2;
    const int listH = panelH - 2;
    if (listH <= 0) return;
    if (sessions_.empty()) {
        drawTextAt(listY, x + 1, truncateUtf8(l10n_.noSessions, w - 2, theme_.ellipsis), w - 2,
                   theme_.attrMuted);
        return;
    }

    const bool showMore = !sidebarExpanded_ && static_cast<int>(sessions_.size()) > listH;
    const int visibleSessions = showMore ? std::max(0, listH - 1) : listH;
    int maxSel = showMore ? visibleSessions : static_cast<int>(sessions_.size()) - 1;
    if (maxSel < 0) maxSel = 0;
    sidebarSel_ = std::clamp(sidebarSel_, 0, maxSel);

    int top = 0;
    if (sidebarExpanded_) {
        if (sidebarSel_ < sidebarScroll_) sidebarScroll_ = sidebarSel_;
        if (sidebarSel_ >= sidebarScroll_ + visibleSessions) {
            sidebarScroll_ = sidebarSel_ - visibleSessions + 1;
        }
        sidebarScroll_ = std::clamp(
            sidebarScroll_, 0,
            std::max(0, static_cast<int>(sessions_.size()) - visibleSessions));
        top = sidebarScroll_;
    }

    const std::string curPath = ::current_session_path();
    const long long now = static_cast<long long>(std::time(nullptr));
    const int timeW = 8;
    const int titleW = std::max(4, w - 2 - timeW - 1);
    for (int i = 0; i < visibleSessions; ++i) {
        const int index = top + i;
        if (index >= static_cast<int>(sessions_.size())) break;
        const SessionInfo& info = sessions_[static_cast<size_t>(index)];
        const int row = listY + i;
        const bool selected = (index == sidebarSel_);
        if (selected) fillRect(row, x + 1, 1, w - 2, theme_.attrBrandPill);
        const int attr = selected ? theme_.attrBrandPill : theme_.attrNormal;
        std::string title = info.title.empty() ? l10n_.untitledSession : info.title;
        if (!curPath.empty() && info.path == curPath) title = theme_.bulletPoint + " " + title;
        drawTextAt(row, x + 1, truncateUtf8(title, titleW, theme_.ellipsis), titleW, attr);
        const long long age = std::max(0LL, now - info.modified);
        const std::string timeText = l10n_.relativeTime(age);
        drawRightText(row, x + w - 1, x + 1 + titleW, timeText,
                      selected ? theme_.attrBrandPill : theme_.attrMuted, theme_.ellipsis);
    }

    if (showMore) {
        const int row = listY + visibleSessions;
        const bool selected = (sidebarSel_ == visibleSessions);
        if (selected) fillRect(row, x + 1, 1, w - 2, theme_.attrBrandPill);
        const int attr = selected ? theme_.attrBrandPill : theme_.attrMuted;
        const std::string more =
            l10n_.sessionsMore(sessions_.size() - static_cast<size_t>(visibleSessions));
        drawTextAt(row, x + 1, truncateUtf8(more, w - 2, theme_.ellipsis), w - 2, attr);
    }
}

//============ App::drawSidebar()-(END) ============


//============ App::drawStats()-(START) ============

/*
    App::drawStats()说明：
    1.绘制统计栏：轮/步、tok/s、累计 token、缓存命中率与上下文窗口占用
    2.调用方式：drawChat 在 layout.statsH > 0 时调用
*/
void App::drawStats(const Metrics& m, const ChatLayout& layout) {
    if (layout.statsH <= 0) return;
    agent::AgentStats stats;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        stats = shared_.stats;
    }

    auto formatTokens = [](uint64_t count) {
        std::ostringstream out;
        if (count >= 1000000ULL) {
            out << std::fixed << std::setprecision(1)
                << (static_cast<double>(count) / 1000000.0) << "M";
        } else if (count >= 1000ULL) {
            const double k = static_cast<double>(count) / 1000.0;
            out << std::fixed << std::setprecision(k >= 10.0 ? 0 : 1) << k << "K";
        } else {
            out << count;
        }
        return out.str();
    };

    const std::string sep = "  " + theme_.separator + "  ";
    std::string line = l10n_.turnStepStats(stats.turns, stats.steps);
    if (stats.gen_seconds > 0.05 && stats.completion_tokens > 0) {
        const double speed = static_cast<double>(stats.completion_tokens) / stats.gen_seconds;
        line += sep + std::to_string(static_cast<long long>(std::llround(speed))) + " tok/s";
    }
    line += sep + formatTokens(stats.total_tokens) + " tok";
    if (stats.prompt_tokens > 0) {
        int cachePercent = static_cast<int>(std::llround(
            100.0 * static_cast<double>(stats.cached_tokens) /
            static_cast<double>(stats.prompt_tokens)));
        cachePercent = std::clamp(cachePercent, 0, 100);
        line += sep + l10n_.cacheHit(cachePercent);
    }
    int contextPercent = 0;
    if (contextWindow_ > 0) {
        contextPercent = static_cast<int>(std::llround(
            100.0 * static_cast<double>(stats.context_tokens) /
            static_cast<double>(contextWindow_)));
        contextPercent = std::clamp(contextPercent, 0, 100);
    }
    line += sep + l10n_.contextUsage(contextPercent);

    const int y = layout.statsY;
    if (y < 0 || y >= m.rows) return;
    drawTextAt(y, m.contentX, truncateUtf8(line, m.contentW, theme_.ellipsis), m.contentW,
               theme_.attrMuted);
}

//============ App::drawStats()-(END) ============


//============ App::drawTranscript()-(START) ============

/*
    App::drawTranscript()说明：
    1.绘制聊天记录区（按滚动位置）
*/
void App::drawTranscript(const Metrics& m, const ChatLayout& layout) {
    const int total = static_cast<int>(transcript_.size());
    const int h = layout.transcriptH;
    const int maxScroll = std::max(0, total - h);

    if (autoFollow_) {
        scrollTop_ = maxScroll;
    } else {
        scrollTop_ = std::clamp(scrollTop_, 0, maxScroll);
    }

    if (total == 0) {
        drawWelcome(m, layout.transcriptY, layout.transcriptX, layout.transcriptW, h);
    } else {
        const int top = scrollTop_;
        for (int i = 0; i < h; ++i) {
            const int index = top + i;
            if (index >= total) break;
            drawRunsAt(layout.transcriptY + i, layout.transcriptX, transcript_[static_cast<size_t>(index)],
                       layout.transcriptW);
        }

        if (total > h) {
            const int sbX = layout.transcriptX + layout.transcriptW;
            if (sbX < m.cols) {
                const int thumb = std::max(1, h * h / total);
                const int maxPos = std::max(1, h - thumb);
                const int pos = (total - h > 0) ? (top * maxPos / (total - h)) : 0;
                for (int i = 0; i < h; ++i) {
                    const bool on = (i >= pos && i < pos + thumb);
                    drawTextAt(layout.transcriptY + i, sbX,
                               on ? theme_.scrollThumb : theme_.vline, 1,
                               on ? theme_.attrBrand : theme_.attrBorder);
                }
            }
        }
    }

    lastTranscriptH_ = h;
    lastTotalLines_ = total;
    lastMaxScroll_ = maxScroll;
}

//============ App::drawTranscript()-(END) ============


//============ App::drawWelcome()-(START) ============

/*
    App::drawWelcome()说明：
    1.绘制空会话时的欢迎提示
*/
void App::drawWelcome(const Metrics&, int y, int x, int w, int h) {
    if (w <= 0 || h <= 0) return;
    std::vector<StyledLine> lines;

    std::string title = std::string("  ") + kBrand + "  ";
    if (textWidth(title) > w) title = truncateUtf8(title, w, theme_.ellipsis);
    lines.push_back(makeRun(title, theme_.attrBrandPill));

    std::string subtitle = l10n_.setupSubtitle + "  " + theme_.separator + "  " + l10n_.version;
    if (textWidth(subtitle) > w) subtitle = truncateUtf8(subtitle, w, theme_.ellipsis);
    lines.push_back(makeRun(subtitle, theme_.attrMuted));
    lines.push_back(StyledLine{});

    {
        StyledLine modelLine;
        const std::string label = l10n_.welcomeModelLabel + ": ";
        appendRun(modelLine, label, theme_.attrMuted);
        const int available = std::max(0, w - textWidth(label));
        std::string model = config_.model;
        if (textWidth(model) > available) model = truncateUtf8(model, available, theme_.ellipsis);
        appendRun(modelLine, model, theme_.attrBrand);
        lines.push_back(std::move(modelLine));
    }
    lines.push_back(StyledLine{});

    std::string tip = l10n_.welcomeTip;
    if (textWidth(tip) > w) tip = truncateUtf8(tip, w, theme_.ellipsis);
    lines.push_back(makeRun(tip, theme_.attrInfo));

    const int total = static_cast<int>(lines.size());
    int startY = y + std::max(0, (h - total) / 2);
    for (int i = 0; i < total; ++i) {
        const int row = startY + i;
        if (row < y || row >= y + h) continue;
        drawCenteredLine(row, x, w, lines[static_cast<size_t>(i)]);
    }
}

//============ App::drawWelcome()-(END) ============


//============ App::drawComposer()-(START) ============

/*
    App::drawComposer()说明：
    1.绘制底部消息输入框及光标位置
*/
void App::drawComposer(const Metrics&, const ChatLayout& layout, bool busy) {
    std::string title = l10n_.inputTitle;
    if (busy) {
        AgentStatus status = AgentStatus::Idle;
        {
            std::lock_guard<std::mutex> lock(shared_.mutex);
            status = shared_.status;
        }
        title += "  " + theme_.separator + "  " +
                 (status == AgentStatus::RunningTool ? l10n_.toolStatus : l10n_.thinkingStatus);
    }

    drawBox(layout.inputY, layout.inputX, layout.inputH, layout.inputW, title,
            theme_.attrBrand, theme_.attrBorder, theme_);

    const int innerX = layout.inputX + 2;
    const int innerW = layout.inputInnerW;
    for (int i = 0; i < layout.inputVisibleLines; ++i) {
        const int lineIndex = layout.inputViewStart + i;
        const int row = layout.inputY + 1 + i;
        if (input_.empty() && i == 0) {
            const std::string placeholder =
                truncateUtf8(l10n_.inputPlaceholder, innerW, theme_.ellipsis);
            drawTextAt(row, innerX, placeholder, innerW, theme_.attrMuted);
            continue;
        }
        if (lineIndex >= 0 && lineIndex < static_cast<int>(layout.inputWrap.lines.size())) {
            const std::string text = toUtf8(layout.inputWrap.lines[static_cast<size_t>(lineIndex)]);
            if (!text.empty()) drawTextAt(row, innerX, text, innerW, theme_.attrNormal);
        }
    }

    const int relLine = layout.cursorVisualLine - layout.inputViewStart;
    if (relLine >= 0 && relLine < layout.inputVisibleLines) {
        const int cursorX = innerX + std::min(layout.cursorVisualCol, std::max(0, innerW - 1));
        setPendingCursor(layout.inputY + 1 + relLine, cursorX);
    }
}

//============ App::drawComposer()-(END) ============


//============ App::ensureTranscriptCache()-(START) ============

/*
    App::ensureTranscriptCache()说明：
    1.根据宽度/状态判断聊天记录缓存是否失效，失效时重建
*/
void App::ensureTranscriptCache(int width, bool compact, int gap) {
    bool need = !cacheValid_ || cacheWidth_ != width || cacheCompact_ != compact ||
                cacheGap_ != gap || cacheShowThinking_ != showThinking_ ||
                cacheExpandTools_ != expandTools_;
    uint64_t version = 0;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        version = shared_.version;
    }
    if (!need && version == cacheVersion_) return;

    std::vector<ChatEntry> snapshot;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        version = shared_.version;
        snapshot = shared_.entries;
    }

    rebuildTranscript(snapshot, width, compact, gap);
    cacheVersion_ = version;
    cacheWidth_ = width;
    cacheCompact_ = compact;
    cacheGap_ = gap;
    cacheShowThinking_ = showThinking_;
    cacheExpandTools_ = expandTools_;
    cacheValid_ = true;
}

//============ App::ensureTranscriptCache()-(END) ============


void App::rebuildTranscript(const std::vector<ChatEntry>& entries, int width, bool compact,
                            int gap) {
    std::vector<StyledLine> out;
    bool hasPrevious = false;
    EntryKind previousKind = EntryKind::Info;

    for (const auto& entry : entries) {
        bool needGap = false;
        if (hasPrevious) {
            if (entry.kind == EntryKind::User) {
                needGap = true;
            } else if (entry.kind == EntryKind::Thinking) {
                needGap = (previousKind == EntryKind::User);
            } else {
                needGap = (previousKind != EntryKind::Thinking);
            }
        }
        if (needGap) {
            for (int i = 0; i < gap; ++i) out.push_back(StyledLine{});
        }
        appendEntryLines(entry, width, compact, out);
        previousKind = entry.kind;
        hasPrevious = true;
    }
    transcript_ = std::move(out);
}

void App::appendEntryLines(const ChatEntry& entry, int width, bool compact,
                           std::vector<StyledLine>& out) {
    if (width < 1) width = 1;

    auto pushIndented = [&](const std::vector<StyledLine>& lines, const StyledLine& prefix) {
        for (const auto& line : lines) out.push_back(withPrefix(line, prefix));
    };

    switch (entry.kind) {
        case EntryKind::User: {
            StyledLine label;
            appendRun(label, theme_.userBar, theme_.attrUser);
            appendRun(label, l10n_.you, theme_.attrUser);
            out.push_back(std::move(label));

            const StyledLine prefix = makeRun(theme_.userBar, theme_.attrUser);
            const int contentWidth = std::max(1, width - lineWidth(prefix));
            auto lines = wrapRuns({{entry.text, theme_.attrNormal}}, contentWidth, true);
            pushIndented(lines, prefix);
            break;
        }
        case EntryKind::Assistant: {
            StyledLine label;
            appendRun(label, "  ", theme_.attrNormal);
            appendRun(label, theme_.bulletPoint, theme_.attrAssistant);
            appendRun(label, " " + l10n_.assistant, theme_.attrAssistant);
            out.push_back(std::move(label));

            MarkdownStyles md;
            md.normal = theme_.attrNormal;
            md.bold = A_BOLD;
            md.heading = theme_.attrHeading;
            md.code = theme_.attrCode;
            md.quote = theme_.attrQuote;
            md.bullet = theme_.attrAssistant;
            md.rule = theme_.attrMuted;
            md.codeGutter = theme_.codeGutter;
            md.bulletGlyph = theme_.bulletGlyph;
            md.ruleGlyph = theme_.ruleGlyph;

            const int contentWidth = std::max(1, width - 2);
            auto lines = renderMarkdown(entry.text, contentWidth, md);
            pushIndented(lines, makeRun("  ", theme_.attrNormal));
            break;
        }
        case EntryKind::Thinking: {
            const size_t chars = decodeUtf8(entry.text).size();
            if (!showThinking_) {
                StyledLine line;
                appendRun(line, "  ", theme_.attrNormal);
                appendRun(line, theme_.thinkingGlyph, theme_.attrMuted);
                appendRun(line, l10n_.thinkingCollapsed(chars), theme_.attrThinking);
                out.push_back(std::move(line));
            } else {
                StyledLine label;
                appendRun(label, "  ", theme_.attrNormal);
                appendRun(label, theme_.thinkingGlyph, theme_.attrMuted);
                appendRun(label, l10n_.thinking, theme_.attrThinking);
                out.push_back(std::move(label));

                StyledLine prefix;
                appendRun(prefix, "  ", theme_.attrNormal);
                appendRun(prefix, theme_.codeGutter, theme_.attrMuted);
                const int contentWidth = std::max(1, width - lineWidth(prefix));
                auto lines = wrapRuns({{entry.text, theme_.attrThinking}}, contentWidth, true);
                pushIndented(lines, prefix);
            }
            break;
        }
        case EntryKind::Tool: {
            const std::string toolName = entry.tool_name.empty() ? l10n_.tool : entry.tool_name;
            StyledLine firstPrefix;
            appendRun(firstPrefix, "  ", theme_.attrNormal);
            appendRun(firstPrefix, theme_.toolGlyph, theme_.attrTool);
            appendRun(firstPrefix, toolName, theme_.attrTool);
            if (entry.tool_args.empty()) {
                out.push_back(std::move(firstPrefix));
            } else {
                appendRun(firstPrefix, " ", theme_.attrNormal);
                StyledLine continuationPrefix;
                appendRun(continuationPrefix,
                          std::string(static_cast<size_t>(lineWidth(firstPrefix)), ' '),
                          theme_.attrNormal);
                const int contentWidth = std::max(1, width - lineWidth(firstPrefix));
                const auto commandLines =
                    wrapRuns({{entry.tool_args, theme_.attrCode}}, contentWidth, true);
                for (size_t lineIndex = 0; lineIndex < commandLines.size(); ++lineIndex) {
                    out.push_back(withPrefix(commandLines[lineIndex],
                                             lineIndex == 0 ? firstPrefix : continuationPrefix));
                }
            }

            if (trimWhitespace(entry.tool_result).empty()) {
                StyledLine line;
                appendRun(line, "  ", theme_.attrNormal);
                appendRun(line, l10n_.noOutput, theme_.attrMuted);
                out.push_back(std::move(line));
            } else {
                std::string result = entry.tool_result;
                while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
                    result.pop_back();
                }
                StyledLine prefix;
                appendRun(prefix, "  ", theme_.attrNormal);
                appendRun(prefix, theme_.codeGutter, theme_.attrMuted);
                const int contentWidth = std::max(1, width - lineWidth(prefix));
                auto lines = wrapRuns({{result, theme_.attrCode}}, contentWidth, true);
                const size_t maxLines = static_cast<size_t>(compact ? 3 : 6);
                const bool collapsed = !expandTools_ && lines.size() > maxLines;
                if (collapsed) {
                    const size_t hidden = lines.size() - maxLines;
                    lines.resize(maxLines);
                    pushIndented(lines, prefix);
                    StyledLine more;
                    appendRun(more, "  ", theme_.attrNormal);
                    appendRun(more, l10n_.toolMore(hidden), theme_.attrMuted);
                    out.push_back(std::move(more));
                } else {
                    pushIndented(lines, prefix);
                }
            }
            break;
        }
        case EntryKind::Error: {
            StyledLine label;
            appendRun(label, "  ", theme_.attrNormal);
            appendRun(label, theme_.errorGlyph, theme_.attrError);
            appendRun(label, l10n_.error, theme_.attrError);
            out.push_back(std::move(label));

            const StyledLine prefix = makeRun("  ", theme_.attrNormal);
            const int contentWidth = std::max(1, width - lineWidth(prefix));
            auto lines = wrapRuns({{entry.text, theme_.attrError}}, contentWidth, true);
            pushIndented(lines, prefix);
            break;
        }
        case EntryKind::Info: {
            StyledLine label;
            appendRun(label, "  ", theme_.attrNormal);
            appendRun(label, theme_.infoGlyph, theme_.attrInfo);
            appendRun(label, l10n_.info, theme_.attrInfo);
            out.push_back(std::move(label));

            const StyledLine prefix = makeRun("  ", theme_.attrNormal);
            const int contentWidth = std::max(1, width - lineWidth(prefix));
            auto lines = wrapRuns({{entry.text, theme_.attrInfo}}, contentWidth, true);
            pushIndented(lines, prefix);
            break;
        }
    }
}


//============ App::drawSetup()-(START) ============

/*
    App::drawSetup()说明：
    1.绘制设置界面：模型服务地址、API 密钥、模型 ID 三个输入字段
*/
void App::drawSetup(const Metrics& m) {
    const std::string labels[3] = {l10n_.providerLabel, l10n_.apiKeyLabel, l10n_.modelLabel};
    const std::string hints[3] = {l10n_.providerHint, l10n_.apiKeyHint, l10n_.modelHint};

    const bool boxed = m.rows >= 19;
    const int cardW = scaledWidth(78, m.scale, m.contentW);
    const int cardX = std::max(0, (m.cols - cardW) / 2);
    // Four equal spaces around and between the three input fields.
    const int extra = std::clamp(static_cast<int>(std::lround((m.scale - 1) * 4)),
                                 0, std::max(0, (m.rows - m.footerH - 19) / 4));
    const int cardH = boxed ? 15 + 4 * extra : 5;
    int belowH = 1;

    bool showBrand = true;
    bool showSubtitle = (m.rows >= 18);
    bool showGap = (m.rows >= 14);

    auto totalNeeded = [&]() {
        return (showBrand ? 1 : 0) + (showSubtitle ? 1 : 0) + (showGap ? 1 : 0) + cardH + belowH;
    };
    const int availableRows = m.rows - m.footerH;
    while (totalNeeded() > availableRows) {
        if (showSubtitle) {
            showSubtitle = false;
        } else if (showGap) {
            showGap = false;
        } else if (showBrand) {
            showBrand = false;
        } else if (belowH > 0) {
            belowH = 0;
        } else {
            break;
        }
    }

    const int total = totalNeeded();
    const int startY = std::max(0, (availableRows - total) / 2);
    int y = startY;

    if (showBrand) {
        const std::string pill = std::string("  ") + kBrand + "  ";
        drawCenteredText(y, 0, m.cols, pill, theme_.attrBrandPill, theme_.ellipsis);
        ++y;
    }
    if (showSubtitle) {
        const std::string subtitle =
            l10n_.setupSubtitle + "  " + theme_.separator + "  " + l10n_.version;
        drawCenteredText(y, 0, m.cols, subtitle, theme_.attrMuted, theme_.ellipsis);
        ++y;
    }
    if (showGap) ++y;

    const int cardY = y;
    const int cardBottom = cardY + cardH;
    drawBox(cardY, cardX, cardH, cardW, l10n_.setupTitle, theme_.attrBrand, theme_.attrBorder, theme_);

    if (boxed) {
        const int fieldX = cardX + 2;
        const int fieldW = cardW - 4;
        for (int i = 0; i < 3; ++i) {
            const int fieldTop = cardY + 2 + extra + i * (4 + extra);
            drawFieldBox(fieldTop, fieldX, fieldW, labels[i], fields_[i], fieldCursor_[i],
                         i == focus_, i == 1 && !revealKey_, hints[i]);
        }
    } else {
        int labelWidth = 0;
        for (int i = 0; i < 3; ++i) labelWidth = std::max(labelWidth, textWidth(labels[i]));
        const int fieldX = cardX + 2;
        const int fieldW = cardW - 4;
        for (int i = 0; i < 3; ++i) {
            const int row = cardY + 1 + i;
            drawFieldInline(row, fieldX, fieldW, labelWidth, labels[i], fields_[i],
                            fieldCursor_[i], i == focus_, i == 1 && !revealKey_, hints[i]);
        }
    }

    if (belowH > 0 && cardBottom < m.rows - m.footerH) {
        const std::string text = setupError_.empty() ? l10n_.apiKeyNote : setupError_;
        const int attr = setupError_.empty() ? theme_.attrMuted : theme_.attrError;
        std::string shown = text;
        if (textWidth(shown) > m.contentW) {
            shown = truncateUtf8(shown, m.contentW, theme_.ellipsis);
        }
        const int shownWidth = textWidth(shown);
        const int tx = m.contentX + std::max(0, (m.contentW - shownWidth) / 2);
        drawTextAt(cardBottom, tx, shown, m.contentW, attr);
    }

    auto hintsOut = l10n_.setupHints;
    if (settingsFromChat_) {
        for (auto& hint : hintsOut) {
            if (hint.first == "Esc") hint.second = l10n_.back;
        }
    }
    drawFooter(m, hintsOut);
}

//============ App::drawSetup()-(END) ============


void App::drawFieldBox(int y, int x, int w, const std::string& label,
                       const std::u32string& value, size_t cursor, bool focused, bool masked,
                       const std::string& hint) {
    const int borderAttr = focused ? theme_.attrBrand : theme_.attrBorder;
    const int titleAttr = focused ? theme_.attrBrand : theme_.attrMuted;
    drawBox(y, x, 3, w, label, titleAttr, borderAttr, theme_);

    const int innerX = x + 2;
    const int innerW = w - 4;
    if (innerW < 1) return;

    const FieldDisplay display = makeFieldDisplay(value, cursor, masked, maskCodepoint(), hint);
    size_t start = 0;
    int cursorCol = 0;
    computeFieldWindow(display.text, display.cursor, innerW, start, cursorCol);
    const std::string shown = toUtf8(display.text.substr(start));
    drawTextAt(y + 1, innerX, shown, innerW,
               display.placeholder ? theme_.attrMuted : theme_.attrNormal);
    if (focused) {
        setPendingCursor(y + 1, innerX + std::min(cursorCol, std::max(0, innerW - 1)));
    }
}

void App::drawFieldInline(int y, int x, int w, int labelWidth, const std::string& label,
                          const std::u32string& value, size_t cursor, bool focused, bool masked,
                          const std::string& hint) {
    if (w < 6) return;
    int maxLabel = std::max(0, w - 10);
    int labelW = std::min(labelWidth, maxLabel);
    const int valueX = x + 2 + labelW + 2;
    const int valueW = std::max(1, x + w - valueX);

    if (focused) {
        drawTextAt(y, x, theme_.focusGlyph, 1, theme_.attrBrand);
    }
    std::string shownLabel = label;
    if (textWidth(shownLabel) > labelW) shownLabel = truncateUtf8(shownLabel, labelW, theme_.ellipsis);
    drawTextAt(y, x + 2, shownLabel, labelW, focused ? theme_.attrBrand : theme_.attrMuted);

    const FieldDisplay display = makeFieldDisplay(value, cursor, masked, maskCodepoint(), hint);
    size_t start = 0;
    int cursorCol = 0;
    computeFieldWindow(display.text, display.cursor, valueW, start, cursorCol);
    const std::string shown = toUtf8(display.text.substr(start));
    drawTextAt(y, valueX, shown, valueW,
               display.placeholder ? theme_.attrMuted : theme_.attrNormal);
    if (focused) {
        setPendingCursor(y, valueX + std::min(cursorCol, std::max(0, valueW - 1)));
    }
}


//============ App::buildHelpLines()-(START) ============

/*
    App::buildHelpLines()说明：
    1.生成帮助界面的各行内容（快捷键、斜杠命令、环境变量等）
*/
std::vector<StyledLine> App::buildHelpLines(int width) const {
    std::vector<StyledLine> out;
    if (width < 1) width = 1;

    int maxKey = 0;
    for (const auto& item : l10n_.helpItems) {
        if (!item.key.empty()) maxKey = std::max(maxKey, textWidth(item.key));
    }
    const int keyColumn = std::min(maxKey, std::max(10, width - 16));
    bool previousWasKey = false;

    for (const auto& item : l10n_.helpItems) {
        if (item.key.empty()) {
            if (previousWasKey && !out.empty()) out.push_back(StyledLine{});
            auto lines = wrapRuns({{item.desc, theme_.attrNormal}}, width, true);
            for (auto& line : lines) out.push_back(std::move(line));
            previousWasKey = false;
            continue;
        }

        std::string key = item.key;
        if (textWidth(key) > keyColumn) key = truncateUtf8(key, keyColumn, theme_.ellipsis);
        key.append(static_cast<size_t>(std::max(0, keyColumn - textWidth(key))), ' ');
        const int descWidth = std::max(1, width - keyColumn - 2);
        auto descLines = wrapRuns({{item.desc, theme_.attrNormal}}, descWidth, true);

        StyledLine prefix;
        appendRun(prefix, key, theme_.attrBrand);
        appendRun(prefix, "  ", theme_.attrNormal);
        StyledLine continuation;
        appendRun(continuation,
                  std::string(static_cast<size_t>(keyColumn + 2), ' '), theme_.attrNormal);
        for (size_t lineIndex = 0; lineIndex < descLines.size(); ++lineIndex) {
            out.push_back(withPrefix(descLines[lineIndex],
                                     lineIndex == 0 ? prefix : continuation));
        }
        previousWasKey = true;
    }
    return out;
}

//============ App::buildHelpLines()-(END) ============


//============ App::drawHelp()-(START) ============

/*
    App::drawHelp()说明：
    1.绘制帮助弹出界面
*/
void App::drawHelp(const Metrics& m) {
    const int boxW = scaledWidth(84, m.scale, m.contentW);
    const int innerW = std::max(1, boxW - 4);
    const auto lines = buildHelpLines(innerW);
    const int maxBoxH = std::max(4, m.rows - 2);
    int boxH = std::min(maxBoxH, static_cast<int>(lines.size()) + 2);
    if (boxH < 4) boxH = 4;
    const int innerH = boxH - 2;

    helpMaxScroll_ = std::max(0, static_cast<int>(lines.size()) - innerH);
    helpScroll_ = std::clamp(helpScroll_, 0, helpMaxScroll_);

    const int x = std::max(0, (m.cols - boxW) / 2);
    const int y = std::max(0, (m.rows - boxH) / 2);
    fillRect(y, x, boxH, boxW, theme_.attrNormal);
    drawBox(y, x, boxH, boxW, l10n_.helpTitle, theme_.attrBrand, theme_.attrBorder, theme_);

    for (int i = 0; i < innerH; ++i) {
        const int index = helpScroll_ + i;
        if (index < 0 || index >= static_cast<int>(lines.size())) break;
        drawRunsAt(y + 1 + i, x + 2, lines[static_cast<size_t>(index)], innerW);
    }

    if (static_cast<int>(lines.size()) > innerH) {
        const int sbX = x + boxW - 2;
        const int thumb = std::max(1, innerH * innerH / static_cast<int>(lines.size()));
        const int pos = (helpMaxScroll_ > 0) ? (helpScroll_ * (innerH - thumb) / helpMaxScroll_) : 0;
        for (int i = 0; i < innerH; ++i) {
            const bool on = (i >= pos && i < pos + thumb);
            drawTextAt(y + 1 + i, sbX, on ? theme_.scrollThumb : theme_.vline, 1,
                       on ? theme_.attrBrand : theme_.attrBorder);
        }
    }
}

//============ App::drawHelp()-(END) ============


//============ App::maskCodepoint()-(START) ============

/*
    App::maskCodepoint()说明：
    1.返回密钥掩码使用的字符（Unicode 下为 •）
*/
char32_t App::maskCodepoint() const {
    const std::vector<char32_t> cps = decodeUtf8(theme_.maskGlyph);
    return cps.empty() ? U'*' : cps[0];
}

//============ App::maskCodepoint()-(END) ============


//============ App::handleKey()-(START) ============

/*
    App::handleKey()说明：
    1.分发键盘事件：关闭帮助、特殊键处理，再转交给设置或聊天处理函数
*/
void App::handleKey(int rc, wint_t ch) {
    if (rc == KEY_CODE_YES) {
        const int key = static_cast<int>(ch);
        if (key == kPasteBegin) {
            pasteMode_ = true;
            return;
        }
        if (key == kPasteEnd) {
            pasteMode_ = false;
            return;
        }
        if (key == KEY_RESIZE) {
            handleResize();
            return;
        }
        if (key == KEY_F(1)) {
            toggleHelp();
            return;
        }
        if (key == KEY_F(2)) {
            changeZoom(0.25f);
            return;
        }
        if (key == KEY_F(3)) {
            changeZoom(-0.25f);
            return;
        }
        if (key == KEY_F(4)) {
            resetZoom();
            return;
        }
        if (key == KEY_F(5)) {
            setNotice(l10n_.modelSelectUnimplemented, true);
            return;
        }
        if (key == KEY_F(6)) {
            setNotice(l10n_.thinkingSelectUnimplemented, true);
            return;
        }
        if (helpOpen_) {
            handleHelpKey(key, 0, true);
            return;
        }
        if (sidebarFocused_) {
            handleSidebarKey(key, 0, true);
            return;
        }
        if (screen_ == Screen::Setup) {
            handleSetupKey(key, 0, true);
        } else {
            handleChatKey(key, 0, true);
        }
        return;
    }

    if (ch == 17) { // Ctrl+Q
        quit_ = true;
        return;
    }
    if (ch == 3) { // Ctrl+C
        handleCtrlC();
        return;
    }
    if (helpOpen_) {
        handleHelpKey(0, ch, false);
        return;
    }
    if (ch == 14) { // Ctrl+N
        if (screen_ != Screen::Chat) return;
        newSession();
        return;
    }
    if (ch == 16) { // Ctrl+P
        if (screen_ != Screen::Chat) return;
        openSettings();
        return;
    }
    if (ch == 2) { // Ctrl+B
        if (screen_ != Screen::Chat) return;
        deleteArmed_ = false;
        if (!sidebarOpen_) {
            if (getmaxx(stdscr) < 80) {
                setNotice(l10n_.sidebarTooNarrow, true);
                return;
            }
            sidebarOpen_ = true;
            sidebarFocused_ = true;
            refreshSessions();
        } else if (!sidebarFocused_) {
            sidebarFocused_ = true;
            refreshSessions();
        } else {
            sidebarOpen_ = false;
            sidebarFocused_ = false;
        }
        cacheValid_ = false;
        return;
    }
    if (sidebarFocused_) {
        handleSidebarKey(0, ch, false);
        return;
    }
    if (screen_ == Screen::Setup) {
        handleSetupKey(0, ch, false);
    } else {
        handleChatKey(0, ch, false);
    }
}

//============ App::handleKey()-(END) ============


//============ App::handleCtrlC()-(START) ============

/*
    App::handleCtrlC()说明：
    1.处理 Ctrl+C：正在生成时取消，否则两次切分退出
*/
void App::handleCtrlC() {
    if (agent_.busy()) {
        requestCancel();
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - lastCtrlC_ <= std::chrono::milliseconds(1500)) {
        quit_ = true;
        return;
    }
    lastCtrlC_ = now;
    setNotice(l10n_.ctrlCAgain);
}

//============ App::handleCtrlC()-(END) ============


//============ App::requestCancel()-(START) ============

/*
    App::requestCancel()说明：
    1.向 Agent 请求取消当前生成并显示取消提示
*/
void App::requestCancel() {
    if (!agent_.busy()) return;
    cancelArmed_ = false;
    agent_.cancel();
    cancelPending_ = true;
    setNotice(l10n_.cancelling);
}

//============ App::requestCancel()-(END) ============


//============ App::toggleHelp()-(START) ============

/*
    App::toggleHelp()说明：
    1.打开或关闭帮助界面
*/
void App::toggleHelp() {
    helpOpen_ = !helpOpen_;
    if (helpOpen_) helpScroll_ = 0;
}

//============ App::toggleHelp()-(END) ============


//============ App::handleHelpKey()-(START) ============

/*
    App::handleHelpKey()说明：
    1.处理帮助界面的按键（关闭、滚动）
*/
void App::handleHelpKey(int key, wint_t ch, bool isKey) {
    if (pasteMode_) return;
    auto scrollBy = [&](int delta) {
        helpScroll_ = std::clamp(helpScroll_ + delta, 0, std::max(0, helpMaxScroll_));
    };
    if (isKey) {
        switch (key) {
            case KEY_UP:
                scrollBy(-1);
                return;
            case KEY_DOWN:
                scrollBy(1);
                return;
            case KEY_PPAGE:
                scrollBy(-std::max(1, LINES / 2));
                return;
            case KEY_NPAGE:
                scrollBy(std::max(1, LINES / 2));
                return;
            case KEY_HOME:
                helpScroll_ = 0;
                return;
            case KEY_END:
                helpScroll_ = std::max(0, helpMaxScroll_);
                return;
            case KEY_ENTER:
                helpOpen_ = false;
                return;
            default:
                return;
        }
    }
    switch (ch) {
        case 27:
        case 'q':
        case '?':
            helpOpen_ = false;
            return;
        case 'j':
            scrollBy(1);
            return;
        case 'k':
            scrollBy(-1);
            return;
        default:
            return;
    }
}

//============ App::handleHelpKey()-(END) ============


//============ App::handleSidebarKey()-(START) ============

/*
    App::handleSidebarKey()说明：
    1.会话管理器按键：上下选择、Enter 打开、n 新建、d 删除（连按两次确认）、e 展开、Esc 返回输入框
    2.调用方式：handleKey 在侧栏获得焦点时调用
*/
void App::handleSidebarKey(int key, wint_t ch, bool isKey) {
    if (pasteMode_) return;

    const bool deleteKey = (isKey && key == KEY_DC) || (!isKey && ch == 'd');
    if (!deleteKey) deleteArmed_ = false;

    int rows = 0;
    int cols = 0;
    getmaxyx(stdscr, rows, cols);
    const Metrics m = currentMetrics(rows, cols);
    const int panelH = m.rows - m.headerH - m.footerH;
    const int listH = std::max(1, panelH - 2);
    const bool showMore = !sidebarExpanded_ && static_cast<int>(sessions_.size()) > listH;
    const int visibleSessions =
        showMore ? std::max(0, listH - 1)
                 : std::min(listH, static_cast<int>(sessions_.size()));
    const int maxSel = showMore ? visibleSessions
                                : std::max(0, static_cast<int>(sessions_.size()) - 1);
    sidebarSel_ = std::clamp(sidebarSel_, 0, std::max(0, maxSel));

    auto moveSelection = [&](int delta) {
        sidebarSel_ = std::clamp(sidebarSel_ + delta, 0, std::max(0, maxSel));
    };
    auto activate = [&]() {
        if (showMore && sidebarSel_ == visibleSessions) {
            sidebarExpanded_ = true;
            sidebarScroll_ = 0;
            return;
        }
        if (sidebarSel_ >= 0 && sidebarSel_ < static_cast<int>(sessions_.size())) {
            openSession(sessions_[static_cast<size_t>(sidebarSel_)].path);
        }
    };
    auto toggleExpand = [&]() {
        if (static_cast<int>(sessions_.size()) <= listH) return;
        sidebarExpanded_ = !sidebarExpanded_;
        sidebarScroll_ = 0;
        if (!sidebarExpanded_) {
            const int shown = std::max(0, listH - 1);
            if (sidebarSel_ > shown) sidebarSel_ = shown;
        }
    };
    auto deleteSelected = [&]() {
        if (showMore && sidebarSel_ == visibleSessions) return;
        if (sidebarSel_ < 0 || sidebarSel_ >= static_cast<int>(sessions_.size())) return;
        if (agent_.busy()) {
            setNotice(l10n_.busyNotice, true);
            return;
        }
        const std::string path = sessions_[static_cast<size_t>(sidebarSel_)].path;
        const auto now = std::chrono::steady_clock::now();
        if (!deleteArmed_ || deleteArmedPath_ != path ||
            now - deleteArmedAt_ > std::chrono::milliseconds(2000)) {
            deleteArmed_ = true;
            deleteArmedPath_ = path;
            deleteArmedAt_ = now;
            setNotice(l10n_.deleteConfirm);
            return;
        }
        deleteArmed_ = false;
        deleteArmedPath_.clear();
        const int index = sidebarSel_;
        const bool wasCurrent = (path == ::current_session_path());
        if (!::delete_session(path)) {
            setNotice(l10n_.sessionDeleteFailed, true);
            refreshSessions(false, index);
            return;
        }
        if (wasCurrent) {
            newSession();
            setNotice(l10n_.sessionDeleted);
        } else {
            refreshSessions(false, index);
            setNotice(l10n_.sessionDeleted);
        }
    };

    if (isKey) {
        switch (key) {
            case KEY_UP:
                moveSelection(-1);
                return;
            case KEY_DOWN:
                moveSelection(1);
                return;
            case KEY_PPAGE:
                moveSelection(-std::max(1, listH - 2));
                return;
            case KEY_NPAGE:
                moveSelection(std::max(1, listH - 2));
                return;
            case KEY_HOME:
                sidebarSel_ = 0;
                sidebarScroll_ = 0;
                return;
            case KEY_END:
                sidebarSel_ = maxSel;
                return;
            case KEY_ENTER:
                activate();
                return;
            case KEY_DC:
                deleteSelected();
                return;
            default:
                return;
        }
    }

    switch (ch) {
        case 13:
        case 10:
            activate();
            return;
        case 27: // Esc
            sidebarFocused_ = false;
            return;
        case 2: // Ctrl+B
            sidebarOpen_ = false;
            sidebarFocused_ = false;
            cacheValid_ = false;
            return;
        case 'k':
            moveSelection(-1);
            return;
        case 'j':
            moveSelection(1);
            return;
        case 'd':
            deleteSelected();
            return;
        case 'e':
            toggleExpand();
            return;
        case 's':
            openSettings();
            return;
        case 14: // Ctrl+N
        case 'n':
            newSession();
            return;
        default:
            return;
    }
}

//============ App::handleSidebarKey()-(END) ============


//============ App::changeZoom()-(START) ============

/*
    App::changeZoom()说明：
    1.手动调整布局缩放比例并保存设置
*/
void App::changeZoom(float delta) {
    const float base = effectiveScale();
    manualScaleValue_ = std::clamp(base + delta, 0.5f, 3.0f);
    manualScale_ = true;
    cacheValid_ = false;
    setNotice(l10n_.zoomNotice(manualScaleValue_));
}

//============ App::changeZoom()-(END) ============


//============ App::resetZoom()-(START) ============

/*
    App::resetZoom()说明：
    1.恢复自动缩放
*/
void App::resetZoom() {
    manualScale_ = false;
    cacheValid_ = false;
    setNotice(l10n_.zoomAuto);
}

//============ App::resetZoom()-(END) ============


//============ App::scrollPage()-(START) ============

/*
    App::scrollPage()说明：
    1.按页滚动聊天记录
*/
void App::scrollPage(int direction) {
    const int page = std::max(1, lastTranscriptH_ - 1);
    if (autoFollow_) {
        scrollTop_ = lastMaxScroll_;
        autoFollow_ = false;
    }
    scrollTop_ = std::clamp(scrollTop_ + direction * page, 0, lastMaxScroll_);
    if (scrollTop_ >= lastMaxScroll_) autoFollow_ = true;
}

//============ App::scrollPage()-(END) ============


//============ App::historyUp()-(START) ============

/*
    App::historyUp()说明：
    1.从输入历史中取上一条
*/
void App::historyUp() {
    if (history_.empty()) return;
    if (historyPos_ < 0) {
        draft_ = input_;
        historyPos_ = static_cast<int>(history_.size());
    }
    if (historyPos_ > 0) {
        --historyPos_;
        input_ = history_[static_cast<size_t>(historyPos_)];
        inputCursor_ = input_.size();
        inputViewStart_ = 0;
    }
}

//============ App::historyUp()-(END) ============


//============ App::historyDown()-(START) ============

/*
    App::historyDown()说明：
    1.从输入历史中取下一条或恢复草稿
*/
void App::historyDown() {
    if (historyPos_ < 0) return;
    if (historyPos_ + 1 < static_cast<int>(history_.size())) {
        ++historyPos_;
        input_ = history_[static_cast<size_t>(historyPos_)];
    } else {
        historyPos_ = -1;
        input_ = draft_;
    }
    inputCursor_ = input_.size();
    inputViewStart_ = 0;
}

//============ App::historyDown()-(END) ============


//============ App::handleChatKey()-(START) ============

/*
    App::handleChatKey()说明：
    1.处理聊天界面输入区的按键（编辑、历史、发送、命令）
*/
void App::handleChatKey(int key, wint_t ch, bool isKey) {
    if (pasteMode_) {
        if (isKey) return;
        if (ch == 13 || ch == 10) {
            editInsert(input_, inputCursor_, U'\n', kMaxInputLength);
        } else if (ch == 9) {
            editInsert(input_, inputCursor_, U' ', kMaxInputLength);
            editInsert(input_, inputCursor_, U' ', kMaxInputLength);
        } else if (ch >= 32 && ch != 127) {
            editInsert(input_, inputCursor_, static_cast<char32_t>(ch), kMaxInputLength);
        }
        return;
    }
    if (isKey) {
        switch (key) {
            case KEY_UP:
                historyUp();
                return;
            case KEY_DOWN:
                historyDown();
                return;
            case KEY_LEFT:
                editLeft(input_, inputCursor_);
                return;
            case KEY_RIGHT:
                editRight(input_, inputCursor_);
                return;
            case KEY_HOME:
                editHome(input_, inputCursor_);
                return;
            case KEY_END:
                editEnd(input_, inputCursor_);
                return;
            case KEY_BACKSPACE:
                editBackspace(input_, inputCursor_);
                return;
            case KEY_DC:
                editDelete(input_, inputCursor_);
                return;
            case KEY_PPAGE:
                scrollPage(-1);
                return;
            case KEY_NPAGE:
                scrollPage(1);
                return;
            case KEY_ENTER:
                submitInput();
                return;
            default:
                return;
        }
    }

    switch (ch) {
        case 27: // Esc
            if (agent_.busy()) {
                const auto now = std::chrono::steady_clock::now();
                if (cancelArmed_ &&
                    now - cancelArmedAt_ <= std::chrono::milliseconds(1500)) {
                    cancelArmed_ = false;
                    requestCancel();
                } else {
                    cancelArmed_ = true;
                    cancelArmedAt_ = now;
                    setNotice(l10n_.escAgainToStop);
                }
            } else {
                notice_.clear();
                cancelArmed_ = false;
            }
            return;
        case 10: // Ctrl+J
            editInsert(input_, inputCursor_, U'\n', kMaxInputLength);
            return;
        case 13: // Enter
            submitInput();
            return;
        case 9: // Tab
            editInsert(input_, inputCursor_, U' ', kMaxInputLength);
            editInsert(input_, inputCursor_, U' ', kMaxInputLength);
            return;
        case 1: // Ctrl+A
            editHome(input_, inputCursor_);
            return;
        case 5: // Ctrl+E
            editEnd(input_, inputCursor_);
            return;
        case 21: // Ctrl+U
            editClear(input_, inputCursor_);
            return;
        case 11: // Ctrl+K
            editDeleteToLineEnd(input_, inputCursor_);
            return;
        case 23: // Ctrl+W
            editDeleteWordBack(input_, inputCursor_);
            return;
        case 16: // Ctrl+P
            openSettings();
            return;
        case 20: // Ctrl+T
            showThinking_ = !showThinking_;
            cacheValid_ = false;
            setNotice(showThinking_ ? l10n_.thinkingShown : l10n_.thinkingHidden);
            return;
        case 15: // Ctrl+O
            expandTools_ = !expandTools_;
            cacheValid_ = false;
            setNotice(expandTools_ ? l10n_.toolsShown : l10n_.toolsHidden);
            return;
        case 12: // Ctrl+L
            clearok(stdscr, TRUE);
            return;
        case 8:
        case 127:
            editBackspace(input_, inputCursor_);
            return;
        default:
            break;
    }

    if (ch >= 32 && ch != 127) {
        editInsert(input_, inputCursor_, static_cast<char32_t>(ch), kMaxInputLength);
    }
}

//============ App::handleChatKey()-(END) ============


//============ App::handleSetupKey()-(START) ============

/*
    App::handleSetupKey()说明：
    1.处理设置界面的按键（字段切换、编辑、校验、开始）
*/
void App::handleSetupKey(int key, wint_t ch, bool isKey) {
    if (pasteMode_) {
        if (isKey) return;
        if (ch == 13 || ch == 10 || ch == 9) return;
        if (ch >= 32 && ch != 127) {
            setupError_.clear();
            editInsert(fields_[static_cast<size_t>(focus_)],
                       fieldCursor_[static_cast<size_t>(focus_)], static_cast<char32_t>(ch),
                       kMaxFieldLength);
        }
        return;
    }
    if (isKey) {
        switch (key) {
            case KEY_UP:
                fieldFocusMove(-1);
                return;
            case KEY_DOWN:
                fieldFocusMove(1);
                return;
            case KEY_BTAB:
                fieldFocusMove(-1);
                return;
            case KEY_LEFT:
                editLeft(fields_[static_cast<size_t>(focus_)],
                         fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_RIGHT:
                editRight(fields_[static_cast<size_t>(focus_)],
                          fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_HOME:
                editHome(fields_[static_cast<size_t>(focus_)],
                         fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_END:
                editEnd(fields_[static_cast<size_t>(focus_)],
                        fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_BACKSPACE:
                setupError_.clear();
                editBackspace(fields_[static_cast<size_t>(focus_)],
                              fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_DC:
                setupError_.clear();
                editDelete(fields_[static_cast<size_t>(focus_)],
                           fieldCursor_[static_cast<size_t>(focus_)]);
                return;
            case KEY_ENTER:
                setupEnter();
                return;
            default:
                return;
        }
    }

    switch (ch) {
        case 27:
            leaveSetup();
            return;
        case 9:
            fieldFocusMove(1);
            return;
        case 13:
        case 10:
            setupEnter();
            return;
        case 19: // Ctrl+S
            tryStartSetup();
            return;
        case 5: // Ctrl+E
            revealKey_ = !revealKey_;
            return;
        case 1: // Ctrl+A
            editHome(fields_[static_cast<size_t>(focus_)],
                     fieldCursor_[static_cast<size_t>(focus_)]);
            return;
        case 21: // Ctrl+U
            setupError_.clear();
            editClear(fields_[static_cast<size_t>(focus_)],
                      fieldCursor_[static_cast<size_t>(focus_)]);
            return;
        case 11: // Ctrl+K
            setupError_.clear();
            editDeleteToLineEnd(fields_[static_cast<size_t>(focus_)],
                                fieldCursor_[static_cast<size_t>(focus_)]);
            return;
        case 23: // Ctrl+W
            setupError_.clear();
            editDeleteWordBack(fields_[static_cast<size_t>(focus_)],
                               fieldCursor_[static_cast<size_t>(focus_)]);
            return;
        case 8:
        case 127:
            setupError_.clear();
            editBackspace(fields_[static_cast<size_t>(focus_)],
                          fieldCursor_[static_cast<size_t>(focus_)]);
            return;
        default:
            break;
    }

    if (ch >= 32 && ch != 127) {
        setupError_.clear();
        editInsert(fields_[static_cast<size_t>(focus_)],
                   fieldCursor_[static_cast<size_t>(focus_)], static_cast<char32_t>(ch),
                   kMaxFieldLength);
    }
}

//============ App::handleSetupKey()-(END) ============


//============ App::fieldFocusMove()-(START) ============

/*
    App::fieldFocusMove()说明：
    1.在设置界面的三个字段间循环切换焦点
*/
void App::fieldFocusMove(int delta) {
    focus_ = (focus_ + delta + 3) % 3;
    auto& cursor = fieldCursor_[static_cast<size_t>(focus_)];
    cursor = std::min(cursor, fields_[static_cast<size_t>(focus_)].size());
}

//============ App::fieldFocusMove()-(END) ============


//============ App::setupEnter()-(START) ============

/*
    App::setupEnter()说明：
    1.设置界面按 Enter：去下一字段，或在最后一字段时开始
*/
void App::setupEnter() {
    if (focus_ < 2) {
        ++focus_;
        return;
    }
    tryStartSetup();
}

//============ App::setupEnter()-(END) ============


//============ App::tryStartSetup()-(START) ============

/*
    App::tryStartSetup()说明：
    1.校验设置字段并应用配置，成功后进入聊天界面
*/
void App::tryStartSetup() {
    const std::u32string provider = trimU32(fields_[0]);
    const std::u32string apiKey = trimU32(fields_[1]);
    const std::u32string model = trimU32(fields_[2]);

    if (provider.empty()) {
        setupError_ = l10n_.validateProvider;
        focus_ = 0;
        return;
    }
    if (apiKey.empty()) {
        setupError_ = l10n_.validateApiKey;
        focus_ = 1;
        return;
    }
    if (model.empty()) {
        setupError_ = l10n_.validateModel;
        focus_ = 2;
        return;
    }

    const std::string providerUtf8 = toUtf8(provider);
    if (providerUtf8.find(' ') != std::string::npos ||
        providerUtf8.find('\t') != std::string::npos) {
        setupError_ = l10n_.validateProvider;
        focus_ = 0;
        return;
    }

    fields_[0] = provider;
    fields_[1] = apiKey;
    fields_[2] = model;
    for (int i = 0; i < 3; ++i) fieldCursor_[i] = fields_[i].size();

    config_.provider = providerUtf8;
    config_.api_key = toUtf8(apiKey);
    config_.model = toUtf8(model);

    const bool fromChat = settingsFromChat_;
    setupError_.clear();
    revealKey_ = false;
    settingsFromChat_ = false;
    screen_ = Screen::Chat;
    autoFollow_ = true;
    if (fromChat) setNotice(l10n_.providerUpdated);
}

//============ App::tryStartSetup()-(END) ============


//============ App::leaveSetup()-(START) ============

/*
    App::leaveSetup()说明：
    1.退出设置界面返回聊天界面
*/
void App::leaveSetup() {
    if (settingsFromChat_) {
        settingsFromChat_ = false;
        screen_ = Screen::Chat;
        setupError_.clear();
        revealKey_ = false;
    } else {
        quit_ = true;
    }
}

//============ App::leaveSetup()-(END) ============


//============ App::openSettings()-(START) ============

/*
    App::openSettings()说明：
    1.从聊天界面打开设置界面
*/
void App::openSettings() {
    if (agent_.busy()) {
        setNotice(l10n_.busyNotice, true);
        return;
    }
    refreshSetupFieldsFromConfig();
    focus_ = 0;
    setupError_.clear();
    revealKey_ = false;
    sidebarFocused_ = false;
    deleteArmed_ = false;
    settingsFromChat_ = true;
    screen_ = Screen::Setup;
}

//============ App::openSettings()-(END) ============


//============ App::submitInput()-(START) ============

/*
    App::submitInput()说明：
    1.提交当前输入：斜杠命令直接执行，否则追加用户消息并启动 Agent
*/
void App::submitInput() {
    if (agent_.busy()) {
        setNotice(l10n_.busyNotice, true);
        return;
    }

    const std::string utf8 = toUtf8(input_);
    const std::string trimmed = trimWhitespace(utf8);
    if (trimmed.empty()) return;

    if (trimmed[0] == '/') {
        handleCommand(trimmed);
        return;
    }

    if (!agent_.start(config_, utf8)) {
        setNotice(l10n_.busyNotice, true);
        return;
    }

    if (history_.empty() || toUtf8(history_.back()) != utf8) {
        history_.push_back(input_);
    }
    if (history_.size() > 200) history_.erase(history_.begin());
    historyPos_ = -1;
    draft_.clear();
    input_.clear();
    inputCursor_ = 0;
    inputViewStart_ = 0;
    autoFollow_ = true;
}

//============ App::submitInput()-(END) ============


//============ App::handleCommand()-(START) ============

/*
    App::handleCommand()说明：
    1.处理斜杠命令（/help /clear /model /settings /diag /exit 等）
*/
void App::handleCommand(const std::string& trimmed) {
    size_t split = trimmed.find_first_of(" \t\n\r");
    const std::string command =
        lowerCopy(split == std::string::npos ? trimmed : trimmed.substr(0, split));
    const std::string arg =
        split == std::string::npos ? std::string() : trimWhitespace(trimmed.substr(split + 1));

    auto clearInput = [&]() {
        input_.clear();
        inputCursor_ = 0;
        inputViewStart_ = 0;
    };

    if (command == "/help") {
        helpOpen_ = true;
        helpScroll_ = 0;
        clearInput();
        return;
    }
    if (command == "/clear") {
        clearSession();
        clearInput();
        return;
    }
    if (command == "/new") {
        clearInput();
        newSession();
        return;
    }
    if (command == "/settings" || command == "/provider") {
        clearInput();
        openSettings();
        return;
    }
    if (command == "/exit" || command == "/quit") {
        quit_ = true;
        return;
    }
    if (command == "/model") {
        if (arg.empty()) {
            setNotice(l10n_.modelLabelNotice + ": " + config_.model);
        } else {
            config_.model = arg;
            fields_[2] = toU32(arg);
            fieldCursor_[2] = fields_[2].size();
            setNotice(l10n_.modelLabelNotice + " -> " + arg);
        }
        clearInput();
        return;
    }
    if (command == "/diag") {
        std::ostringstream text;
        const char* localeName = std::setlocale(LC_CTYPE, nullptr);
        const char* codeset = nl_langinfo(CODESET);
        const char* term = std::getenv("TERM");
        const char* lang = std::getenv("LANG");
        text << "locale: " << (localeName ? localeName : "?") << "\n"
             << "codeset: " << (codeset ? codeset : "?") << "\n"
             << "TERM: " << (term ? term : "?") << "\n"
             << "LANG: " << (lang ? lang : "?") << "\n"
             << "UI language: " << (l10n_.zh ? "zh" : "en") << "\n"
             << "colors: " << (theme_.color ? "on" : "off") << "\n"
             << "glyphs: " << (theme_.unicode ? "unicode" : "ascii") << "\n"
             << "grid: " << getmaxx(stdscr) << "x" << getmaxy(stdscr) << "\n"
             << "effective scale: " << effectiveScale() << " ("
             << (manualScale_ ? "manual" : "auto") << ")";
        ChatEntry entry;
        entry.kind = EntryKind::Info;
        entry.text = text.str();
        {
            std::lock_guard<std::mutex> lock(shared_.mutex);
            shared_.addEntry(std::move(entry));
        }
        clearInput();
        return;
    }

    setNotice(l10n_.unknownCommand, true);
}

//============ App::handleCommand()-(END) ============


//============ App::resetStats()-(START) ============

/*
    App::resetStats()说明：
    1.清零当前会话的轮/步、token 与耗时统计
    2.调用方式：新建会话、切换会话与 /clear 时调用
*/
void App::resetStats() {
    std::lock_guard<std::mutex> lock(shared_.mutex);
    shared_.stats = agent::AgentStats{};
}

//============ App::resetStats()-(END) ============


//============ App::refreshSessions()-(START) ============

/*
    App::refreshSessions()说明：
    1.重新读取会话列表；默认优先选中当前会话，也可以按调用方给的索引保持选中项
    2.调用方式：侧栏打开、一轮结束、切换/新建/清空会话后调用
*/
void App::refreshSessions(bool preferCurrent, int preferredIndex) {
    sessions_ = list_session_infos();
    int selected = -1;
    if (preferCurrent) {
        const std::string current = ::current_session_path();
        if (!current.empty()) {
            for (size_t i = 0; i < sessions_.size(); ++i) {
                if (sessions_[i].path == current) {
                    selected = static_cast<int>(i);
                    break;
                }
            }
        }
    }
    if (selected < 0) {
        if (sessions_.empty()) {
            selected = 0;
        } else {
            const int preferred = preferredIndex >= 0 ? preferredIndex : sidebarSel_;
            selected = std::clamp(preferred, 0, static_cast<int>(sessions_.size()) - 1);
        }
    }
    sidebarSel_ = std::max(0, selected);
}

//============ App::refreshSessions()-(END) ============


//============ App::openSession()-(START) ============

/*
    App::openSession()说明：
    1.从会话侧栏选择某个会话：读取文件、重建 system 消息与聊天条目、清零统计
    2.调用方式：handleSidebarKey 中按 Enter 时调用
*/
void App::openSession(const std::string& path) {
    if (agent_.busy()) {
        setNotice(l10n_.busyNotice, true);
        return;
    }

    Requests loaded;
    if (!load_session_path(path, loaded)) {
        setNotice(l10n_.sessionLoadFailed, true);
        return;
    }

    auto& messages = loaded.messages;
    messages.erase(std::remove_if(messages.begin(), messages.end(),
                                  [](const Requests::Messages& message) {
                                      return message.role == "system";
                                  }),
                   messages.end());
    Requests::Messages systemMessage;
    systemMessage.role = "system";
    systemMessage.content = system_prompt_;
    messages.insert(messages.begin(), std::move(systemMessage));

    uint64_t turns = 0;
    uint64_t steps = 0;
    for (const auto& message : messages) {
        if (message.role == "user") ++turns;
        else if (message.role == "assistant") ++steps;
    }

    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        req_.messages = std::move(messages);
        shared_.entries.clear();
        rebuildEntriesFromRequest();
        ++shared_.version;
        shared_.status = AgentStatus::Idle;
        shared_.stats = agent::AgentStats{};
        shared_.stats.turns = turns;
        shared_.stats.steps = steps;
    }
    cacheValid_ = false;
    transcript_.clear();
    input_.clear();
    inputCursor_ = 0;
    inputViewStart_ = 0;
    historyPos_ = -1;
    draft_.clear();
    autoFollow_ = true;
    scrollTop_ = 0;
    sidebarExpanded_ = false;
    sidebarScroll_ = 0;
    cancelArmed_ = false;
    deleteArmed_ = false;
    refreshSessions();
    setNotice(l10n_.sessionSwitched);
}

//============ App::openSession()-(END) ============


//============ App::newSession()-(START) ============

/*
    App::newSession()说明：
    1.清空当前消息与界面记录，解除当前会话文件绑定，等下一轮保存时生成新文件
    2.调用方式：会话侧栏按 n / Ctrl+N，或 /new 命令调用
*/
void App::newSession() {
    if (agent_.busy()) {
        setNotice(l10n_.busyNotice, true);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        req_.messages.clear();
        Requests::Messages systemMessage;
        systemMessage.role = "system";
        systemMessage.content = system_prompt_;
        req_.messages.push_back(std::move(systemMessage));
        shared_.entries.clear();
        ++shared_.version;
        shared_.status = AgentStatus::Idle;
    }
    ::start_new_session();
    resetStats();
    cacheValid_ = false;
    transcript_.clear();
    input_.clear();
    inputCursor_ = 0;
    inputViewStart_ = 0;
    historyPos_ = -1;
    draft_.clear();
    autoFollow_ = true;
    scrollTop_ = 0;
    sidebarExpanded_ = false;
    sidebarScroll_ = 0;
    cancelArmed_ = false;
    deleteArmed_ = false;
    refreshSessions();
    setNotice(l10n_.sessionCreated);
}

//============ App::newSession()-(END) ============


//============ App::clearSession()-(START) ============

/*
    App::clearSession()说明：
    1.清空会话消息、界面记录并保存空会话
*/
void App::clearSession() {
    if (agent_.busy()) {
        setNotice(l10n_.busyNotice, true);
        return;
    }
    Requests snapshot;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        req_.messages.clear();
        Requests::Messages systemMessage;
        systemMessage.role = "system";
        systemMessage.content = system_prompt_;
        req_.messages.push_back(std::move(systemMessage));
        shared_.entries.clear();
        ++shared_.version;
        // 在锁外写盘，避免 UI 线程被文件 IO 阻塞。
        snapshot = req_;
    }
    try {
        save_session(snapshot);
    } catch (...) {
    }
    resetStats();
    transcript_.clear();
    cacheValid_ = false;
    autoFollow_ = true;
    scrollTop_ = 0;
    cancelArmed_ = false;
    deleteArmed_ = false;
    refreshSessions();
    setNotice(l10n_.sessionCleared);
}

//============ App::clearSession()-(END) ============


//============ run()-(START) ============

/*
    run()说明：
    1.初始化 locale 与 TUI，加载会话并注入系统提示词，然后构造 App 运行主循环
*/
int run(const std::string& system_prompt) {
    ensureUtf8Locale();
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        std::cerr << "Zoncise-Harness requires an interactive terminal (TTY)." << std::endl;
        return 1;
    }

    if (std::getenv("ZONCISE_DEBUG")) {
        const char* localeName = std::setlocale(LC_CTYPE, nullptr);
        const char* term = std::getenv("TERM");
        std::cerr << "[zoncise] locale=" << (localeName ? localeName : "?")
                  << " codeset=" << nl_langinfo(CODESET)
                  << " TERM=" << (term ? term : "?")
                  << " LANG=" << (std::getenv("LANG") ? std::getenv("LANG") : "?")
                  << std::endl;
    }

    Requests request;
    load_session(request);

    auto& messages = request.messages;
    messages.erase(std::remove_if(messages.begin(), messages.end(),
                                 [](const Requests::Messages& message) {
                                     return message.role == "system";
                                 }),
                   messages.end());
    request.tools.clear();
    Requests::Messages systemMessage;
    systemMessage.role = "system";
    systemMessage.content = system_prompt;
    messages.insert(messages.begin(), std::move(systemMessage));

    App app(request, system_prompt);
    return app.run();
}

//============ run()-(END) ============


} // namespace tui
