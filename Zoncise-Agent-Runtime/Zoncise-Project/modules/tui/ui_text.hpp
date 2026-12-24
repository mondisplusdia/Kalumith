#pragma once

/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 tui 模块的文本、宽度与 Markdown 渲染接口，包含：

    样式与布局结构        StyledRun / MarkdownStyles / InputWrap
    文本工具             decodeUtf8 / textWidth / trimWhitespace
    Markdown 渲染         renderMarkdown
    输入换行            wrapInput

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <cstdint>
#include <string>
#include <vector>

//============ include-(END) ============


namespace tui {

//============ StyledRun-(START) ============

/*
    StyledRun说明：
    1.一段共享同一样式属性的文本
*/
struct StyledRun {
    std::string text;
    int attr = 0;
};

//============ StyledRun-(END) ============


using StyledLine = std::vector<StyledRun>;


//============ MarkdownStyles-(START) ============

/*
    MarkdownStyles说明：
    1.Markdown 渲染使用的各类 ncurses 属性与列表/分隔线字形
*/
struct MarkdownStyles {
    int normal = 0;
    int bold = 0;
    int heading = 0;
    int code = 0;
    int quote = 0;
    int bullet = 0;
    int rule = 0;
    std::string codeGutter = "│ ";
    std::string bulletGlyph = "• ";
    std::string ruleGlyph = "─";
};

//============ MarkdownStyles-(END) ============


//============ VisualPos-(START) ============

/*
    VisualPos说明：
    1.可视行列位置（行号与列号）
*/
struct VisualPos {
    int line = 0;
    int col = 0;
};

//============ VisualPos-(END) ============


//============ InputWrap-(START) ============

/*
    InputWrap说明：
    1.可编辑输入的折行结果与各光标位置的可视坐标
*/
struct InputWrap {
    std::vector<std::u32string> lines;
    // pos[i] is the cursor position immediately before text[i].
    std::vector<VisualPos> pos;
};

//============ InputWrap-(END) ============


std::vector<char32_t> decodeUtf8(const std::string& text);
std::string encodeUtf8(char32_t cp);
std::string encodeUtf8(const std::u32string& text);
int charWidth(char32_t cp);
int textWidth(const std::string& text);
int lineWidth(const StyledLine& line);

std::string trimWhitespace(const std::string& text);
std::string sanitizeText(const std::string& text);
std::string truncateUtf8(const std::string& text, int maxWidth, const std::string& ellipsis = "…");

StyledLine makeRun(const std::string& text, int attr);
void appendRun(StyledLine& line, const std::string& text, int attr);
StyledLine withPrefix(const StyledLine& line, const StyledLine& prefix);

// Wrap styled text to a display width. CJK text may break between characters,
// Latin words stay together when possible.
std::vector<StyledLine> wrapRuns(const std::vector<StyledRun>& runs, int width, bool preserveIndent = true);

// Small, terminal friendly Markdown subset: headings, lists, quotes, rules,
// fenced code and inline `code` / **bold**.
std::vector<StyledLine> renderMarkdown(const std::string& text, int width, const MarkdownStyles& styles);

// Wrap an editable single string (uses embedded '\n' as hard line breaks).
InputWrap wrapInput(const std::u32string& text, int width);

} // namespace tui
