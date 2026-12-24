/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 tui 模块的文本、宽度与 Markdown 渲染实现，包含：

    UTF-8 编解码          decodeUtf8 / encodeUtf8
    宽度计算            textWidth / charWidth / lineWidth
    截断与裁剪            trimWhitespace / sanitizeText / truncateUtf8
    Markdown 渲染         renderMarkdown
    输入换行            wrapInput

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <algorithm>
#include <cwchar>

//--------引用区--------
#include "ui_text.hpp"

//============ include-(END) ============


namespace tui {
namespace {


//============ SChar-(START) ============

/*
    SChar说明：
    1.单个字符及其终端显示宽度、样式属性
*/
struct SChar {
    char32_t cp = 0;
    int width = 0;
    int attr = 0;
};

//============ SChar-(END) ============
//============ Unit-(START) ============

/*
    Unit说明：
    1.换行单元：一组不可拆分的字符（一个 CJK 字符或一个拉丁词）及其宽度
*/
struct Unit {
    std::vector<SChar> chars;
    int width = 0;
    bool space = false;
};

//============ Unit-(END) ============
//============ isOpeningPunct()-(START) ============

/*
    isOpeningPunct()说明：
    1.判断字符是否为左括号/左引号等可悬挂标点，用于换行时的断行策略
*/
bool isOpeningPunct(char32_t cp) {
    switch (cp) {
        case U'(': case U'[': case U'{':
        case U'（': case U'【': case U'《': case U'〈': case U'〔':
        case U'「': case U'『': case U'“': case U'‘':
            return true;
        default:
            return false;
    }
}

//============ isOpeningPunct()-(END) ============


//============ isClosingPunct()-(START) ============

/*
    isClosingPunct()说明：
    1.判断字符是否为右括号/右引号等闭合标点，用于换行时的断行策略
*/
bool isClosingPunct(char32_t cp) {
    switch (cp) {
        case U')': case U']': case U'}':
        case U'）': case U'】': case U'》': case U'〉': case U'〕':
        case U'」': case U'』': case U'”': case U'’':
        case U'，': case U'。': case U'、': case U'；': case U'：':
        case U'？': case U'！': case U'…': case U'—':
            return true;
        default:
            return false;
    }
}

//============ isClosingPunct()-(END) ============


//============ allChars()-(START) ============

/*
    allChars()说明：
    1.判断 Unit 中所有字符是否都满足给定谓词
*/
bool allChars(const Unit& unit, bool (*pred)(char32_t)) {
    if (unit.chars.empty()) return false;
    for (const auto& c : unit.chars) {
        if (!pred(c.cp)) return false;
    }
    return true;
}

//============ allChars()-(END) ============


//============ trimTrailingSpaces()-(START) ============

/*
    trimTrailingSpaces()说明：
    1.去掉 StyledLine 末尾 run 中的行尾空格
*/
void trimTrailingSpaces(StyledLine& line) {
    while (!line.empty()) {
        auto& run = line.back();
        std::vector<char32_t> cps = decodeUtf8(run.text);
        size_t n = cps.size();
        while (n > 0 && cps[n - 1] == U' ') --n;
        if (n == cps.size()) break;
        if (n == 0) {
            line.pop_back();
            continue;
        }
        run.text = encodeUtf8(std::u32string(cps.begin(), cps.begin() + static_cast<long>(n)));
        break;
    }
}

//============ trimTrailingSpaces()-(END) ============


//============ buildUnits()-(START) ============

/*
    buildUnits()说明：
    1.把字符序列拆分为换行单元（连续的拉丁词或单个 CJK 字符），供 wrapSingleLine 使用
*/
std::vector<Unit> buildUnits(const std::vector<SChar>& chars) {
    std::vector<Unit> units;
    const size_t n = chars.size();
    for (size_t i = 0; i < n;) {
        const SChar& c = chars[i];
        if (c.cp == U' ') {
            Unit u;
            u.space = true;
            while (i < n && chars[i].cp == U' ') {
                u.chars.push_back(chars[i]);
                u.width += chars[i].width;
                ++i;
            }
            units.push_back(std::move(u));
        } else if (c.width >= 2) {
            Unit u;
            u.chars.push_back(c);
            u.width += c.width;
            ++i;
            while (i < n && chars[i].width == 0) {
                u.chars.push_back(chars[i]);
                ++i;
            }
            units.push_back(std::move(u));
        } else if (c.width == 0) {
            if (!units.empty() && !units.back().space) {
                units.back().chars.push_back(c);
            } else {
                Unit u;
                u.chars.push_back(c);
                units.push_back(std::move(u));
            }
            ++i;
        } else {
            Unit u;
            while (i < n) {
                const SChar& d = chars[i];
                if (d.cp == U' ' || d.width >= 2) break;
                if (d.width == 0) {
                    u.chars.push_back(d);
                    ++i;
                    continue;
                }
                u.chars.push_back(d);
                u.width += d.width;
                ++i;
            }
            units.push_back(std::move(u));
        }
    }

    // Keep closing punctuation with the preceding unit and opening punctuation
    // with the following one so CJK lines do not start/end with orphaned marks.
    for (size_t i = 0; i < units.size();) {
        Unit& u = units[i];
        if (!u.space && allChars(u, isOpeningPunct) &&
            i + 1 < units.size() && !units[i + 1].space) {
            Unit merged;
            merged.chars = std::move(u.chars);
            merged.chars.insert(merged.chars.end(),
                                units[i + 1].chars.begin(), units[i + 1].chars.end());
            merged.width = u.width + units[i + 1].width;
            units[i + 1] = std::move(merged);
            units.erase(units.begin() + static_cast<long>(i));
            continue;
        }
        if (!u.space && allChars(u, isClosingPunct) &&
            i > 0 && !units[i - 1].space) {
            units[i - 1].chars.insert(units[i - 1].chars.end(),
                                      u.chars.begin(), u.chars.end());
            units[i - 1].width += u.width;
            units.erase(units.begin() + static_cast<long>(i));
            continue;
        }
        ++i;
    }
    return units;
}

//============ buildUnits()-(END) ============


void wrapSingleLine(const std::vector<SChar>& chars, int width, bool preserveIndent,
                    std::vector<StyledLine>& out) {
    if (width < 1) width = 1;
    std::vector<Unit> units = buildUnits(chars);

    StyledLine line;
    int curWidth = 0;
    bool firstVisual = true;
    bool lineHasText = false;
    const size_t outStart = out.size();

    auto flushLine = [&]() {
        trimTrailingSpaces(line);
        out.push_back(line);
        line.clear();
        curWidth = 0;
        lineHasText = false;
        firstVisual = false;
    };
    auto addChar = [&](const SChar& c, bool text) {
        appendRun(line, encodeUtf8(c.cp), c.attr);
        curWidth += c.width;
        if (text) lineHasText = true;
    };
    auto dropLine = [&]() {
        line.clear();
        curWidth = 0;
        lineHasText = false;
        firstVisual = false;
    };

    for (const Unit& u : units) {
        if (u.space) {
            if (line.empty()) {
                if (firstVisual && preserveIndent) {
                    int w = 0;
                    for (const auto& c : u.chars) {
                        if (w + c.width > width) break;
                        addChar(c, false);
                        w += c.width;
                    }
                }
            } else if (curWidth + u.width <= width) {
                for (const auto& c : u.chars) addChar(c, false);
            } else if (lineHasText) {
                flushLine();
            } else {
                dropLine();
            }
        } else {
            if (curWidth + u.width <= width) {
                for (const auto& c : u.chars) addChar(c, true);
            } else {
                if (!line.empty()) {
                    if (lineHasText) {
                        flushLine();
                    } else {
                        dropLine();
                    }
                }
                if (u.width <= width) {
                    for (const auto& c : u.chars) addChar(c, true);
                } else {
                    for (const auto& c : u.chars) {
                        if (!line.empty() && curWidth + c.width > width) {
                            if (lineHasText) {
                                flushLine();
                            } else {
                                dropLine();
                            }
                        }
                        addChar(c, true);
                    }
                }
            }
        }
    }

    if (!line.empty() || out.size() == outStart) {
        flushLine();
    }
}


//============ inlineRuns()-(START) ============

/*
    inlineRuns()说明：
    1.解析行内 Markdown（`code`、**bold**）并生成 StyledRun 列表
*/
std::vector<StyledRun> inlineRuns(const std::string& line, const MarkdownStyles& styles, int baseAttr) {
    std::vector<StyledRun> runs;
    const std::vector<char32_t> cps = decodeUtf8(line);
    bool inCode = false;
    bool inBold = false;

    for (size_t i = 0; i < cps.size(); ++i) {
        char32_t cp = cps[i];
        if (inCode) {
            if (cp == U'`') {
                inCode = false;
            } else {
                appendRun(runs, encodeUtf8(cp), styles.code);
            }
            continue;
        }
        if (cp == U'\\' && i + 1 < cps.size() &&
            (cps[i + 1] == U'`' || cps[i + 1] == U'*' || cps[i + 1] == U'\\')) {
            appendRun(runs, encodeUtf8(cps[i + 1]), inBold ? (baseAttr | styles.bold) : baseAttr);
            ++i;
            continue;
        }
        if (cp == U'`') {
            inCode = true;
            continue;
        }
        if (cp == U'*' && i + 1 < cps.size() && cps[i + 1] == U'*') {
            inBold = !inBold;
            ++i;
            continue;
        }
        int attr = inBold ? (baseAttr | styles.bold) : baseAttr;
        appendRun(runs, encodeUtf8(cp), attr);
    }
    return runs;
}

//============ inlineRuns()-(END) ============


//============ plainRuns()-(START) ============

/*
    plainRuns()说明：
    1.把纯文本包装成单个 StyledRun
*/
std::vector<StyledRun> plainRuns(const std::string& text, int attr) {
    std::vector<StyledRun> runs;
    appendRun(runs, text, attr);
    return runs;
}

//============ plainRuns()-(END) ============


void appendWrapped(std::vector<StyledLine>& out, const std::vector<StyledRun>& runs,
                   int width, const StyledLine& prefix) {
    const int prefixWidth = lineWidth(prefix);
    const int contentWidth = std::max(1, width - prefixWidth);
    std::vector<StyledLine> wrapped = wrapRuns(runs, contentWidth, true);
    for (auto& line : wrapped) {
        StyledLine prefixed = prefix;
        for (const auto& run : line) appendRun(prefixed, run.text, run.attr);
        out.push_back(std::move(prefixed));
    }
}


//============ makeRule()-(START) ============

/*
    makeRule()说明：
    1.生成宽度为 width 的分隔线 StyledRun 列表
*/
std::string makeRule(const std::string& glyph, int width, int attr) {
    std::string rule;
    const int glyphWidth = std::max(1, textWidth(glyph));
    const int count = std::max(1, width / glyphWidth);
    for (int i = 0; i < count; ++i) rule += glyph;
    (void)attr;
    return rule;
}

//============ makeRule()-(END) ============


size_t firstNonSpace(const std::string& line) {
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    return i;
}


//============ isRule()-(START) ============

/*
    isRule()说明：
    1.判断一行是否为 Markdown 分隔线（如 --- 或 ***）
*/
bool isRule(const std::string& line) {
    const size_t start = firstNonSpace(line);
    size_t end = line.size();
    while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t' || line[end - 1] == '\r')) --end;
    if (end - start < 3) return false;
    const char marker = line[start];
    if (marker != '-' && marker != '*' && marker != '_') return false;
    for (size_t i = start; i < end; ++i) {
        if (line[i] != marker && line[i] != ' ') return false;
    }
    return true;
}

//============ isRule()-(END) ============


//============ isFence()-(START) ============

/*
    isFence()说明：
    1.判断一行是否为 Markdown 代码围栏（```）
*/
bool isFence(const std::string& line) {
    const size_t pos = firstNonSpace(line);
    return line.compare(pos, 3, "```") == 0;
}

//============ isFence()-(END) ============


} // namespace


//============ decodeUtf8()-(START) ============

/*
    decodeUtf8()说明：
    1.把 UTF-8 字符串解码为 Unicode 码点数组（非法字节替换为 U+FFFD）
*/
std::vector<char32_t> decodeUtf8(const std::string& text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        unsigned char b0 = static_cast<unsigned char>(text[i]);
        int len = 0;
        char32_t cp = 0;
        if (b0 < 0x80) {
            len = 1;
            cp = b0;
        } else if ((b0 >> 5) == 0x6) {
            len = 2;
            cp = b0 & 0x1F;
        } else if ((b0 >> 4) == 0xE) {
            len = 3;
            cp = b0 & 0x0F;
        } else if ((b0 >> 3) == 0x1E) {
            len = 4;
            cp = b0 & 0x07;
        } else {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        if (i + static_cast<size_t>(len) > text.size()) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        bool ok = true;
        for (int j = 1; j < len; ++j) {
            unsigned char bj = static_cast<unsigned char>(text[i + static_cast<size_t>(j)]);
            if ((bj & 0xC0) != 0x80) {
                ok = false;
                break;
            }
            cp = (cp << 6) | (bj & 0x3F);
        }
        if (ok) {
            if ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) ||
                (len == 4 && cp < 0x10000) || cp > 0x10FFFF ||
                (cp >= 0xD800 && cp <= 0xDFFF)) {
                ok = false;
            }
        }
        if (!ok) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += static_cast<size_t>(len);
    }
    return out;
}

//============ decodeUtf8()-(END) ============


//============ encodeUtf8()-(START) ============

/*
    encodeUtf8()说明：
    1.把单个码点或码点序列编码为 UTF-8 字符串
*/
std::string encodeUtf8(char32_t cp) {
    if (cp <= 0x7F) {
        return std::string(1, static_cast<char>(cp));
    }
    if (cp <= 0x7FF) {
        std::string s(2, '\0');
        s[0] = static_cast<char>(0xC0 | (cp >> 6));
        s[1] = static_cast<char>(0x80 | (cp & 0x3F));
        return s;
    }
    if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
    if (cp <= 0xFFFF) {
        std::string s(3, '\0');
        s[0] = static_cast<char>(0xE0 | (cp >> 12));
        s[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        s[2] = static_cast<char>(0x80 | (cp & 0x3F));
        return s;
    }
    if (cp > 0x10FFFF) cp = 0xFFFD;
    std::string s(4, '\0');
    s[0] = static_cast<char>(0xF0 | (cp >> 18));
    s[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    s[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    s[3] = static_cast<char>(0x80 | (cp & 0x3F));
    return s;
}

//============ encodeUtf8()-(END) ============


//============ encodeUtf8()-(START) ============

/*
    encodeUtf8()说明：
    1.把单个码点或码点序列编码为 UTF-8 字符串
*/
std::string encodeUtf8(const std::u32string& text) {
    std::string out;
    out.reserve(text.size() * 2);
    for (char32_t cp : text) out += encodeUtf8(cp);
    return out;
}

//============ encodeUtf8()-(END) ============


//============ charWidth()-(START) ============

/*
    charWidth()说明：
    1.返回码点在终端中的显示宽度（CJK 宽字符为 2，组合字符为 0）
*/
int charWidth(char32_t cp) {
    if (cp == 0) return 0;
    if (cp < 0x20 || cp == 0x7F) return 0;
    int w = wcwidth(static_cast<wchar_t>(cp));
    if (w < 0) return 1;
    return w;
}

//============ charWidth()-(END) ============


//============ textWidth()-(START) ============

/*
    textWidth()说明：
    1.计算 UTF-8 字符串在终端中的显示宽度
*/
int textWidth(const std::string& text) {
    int width = 0;
    for (char32_t cp : decodeUtf8(text)) width += charWidth(cp);
    return width;
}

//============ textWidth()-(END) ============


//============ lineWidth()-(START) ============

/*
    lineWidth()说明：
    1.计算 StyledLine 的显示宽度（各 run 宽度之和）
*/
int lineWidth(const StyledLine& line) {
    int width = 0;
    for (const auto& run : line) width += textWidth(run.text);
    return width;
}

//============ lineWidth()-(END) ============


//============ trimWhitespace()-(START) ============

/*
    trimWhitespace()说明：
    1.去掉字符串首尾空白（空格、制表符、换行、回车）
*/
std::string trimWhitespace(const std::string& text) {
    size_t start = 0;
    size_t end = text.size();
    while (start < end && (text[start] == ' ' || text[start] == '\t' ||
                           text[start] == '\n' || text[start] == '\r')) {
        ++start;
    }
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' ||
                           text[end - 1] == '\n' || text[end - 1] == '\r')) {
        --end;
    }
    return text.substr(start, end - start);
}

//============ trimWhitespace()-(END) ============


//============ sanitizeText()-(START) ============

/*
    sanitizeText()说明：
    1.清洗文本：规范化换行并移除控制字符，供模型输出/工具输出使用
*/
std::string sanitizeText(const std::string& text) {
    std::u32string out;
    out.reserve(text.size());
    for (char32_t cp : decodeUtf8(text)) {
        if (cp == U'\n' || cp == U'\t') {
            out.push_back(cp);
        } else if (cp == U'\r') {
            // Drop CR so progress bars do not leave a lone control character.
        } else if (cp < 0x20 || cp == 0x7F) {
            // Drop other control characters.
        } else {
            out.push_back(cp);
        }
    }
    return encodeUtf8(out);
}

//============ sanitizeText()-(END) ============


//============ truncateUtf8()-(START) ============

/*
    truncateUtf8()说明：
    1.把字符串截断到不超过 maxWidth 显示宽度，超出时追加省略号
*/
std::string truncateUtf8(const std::string& text, int maxWidth, const std::string& ellipsis) {
    if (maxWidth <= 0) return {};
    if (textWidth(text) <= maxWidth) return text;
    std::string suffix = ellipsis;
    int ellipsisWidth = textWidth(suffix);
    if (ellipsisWidth > maxWidth) {
        ellipsisWidth = 0;
        suffix.clear();
    }
    const int limit = maxWidth - ellipsisWidth;
    std::string out;
    int width = 0;
    for (char32_t cp : decodeUtf8(text)) {
        const int cw = charWidth(cp);
        if (width + cw > limit) break;
        out += encodeUtf8(cp);
        width += cw;
    }
    out += suffix;
    return out;
}

//============ truncateUtf8()-(END) ============


//============ makeRun()-(START) ============

/*
    makeRun()说明：
    1.用文本与属性构造单 run 的 StyledLine
*/
StyledLine makeRun(const std::string& text, int attr) {
    StyledLine line;
    appendRun(line, text, attr);
    return line;
}

//============ makeRun()-(END) ============


//============ appendRun()-(START) ============

/*
    appendRun()说明：
    1.向 StyledLine 追加一个 StyledRun
*/
void appendRun(StyledLine& line, const std::string& text, int attr) {
    if (text.empty()) return;
    if (!line.empty() && line.back().attr == attr) {
        line.back().text += text;
    } else {
        line.push_back({text, attr});
    }
}

//============ appendRun()-(END) ============


//============ withPrefix()-(START) ============

/*
    withPrefix()说明：
    1.把 prefix 行拼接到 line 之前，返回新 StyledLine
*/
StyledLine withPrefix(const StyledLine& line, const StyledLine& prefix) {
    StyledLine out = prefix;
    for (const auto& run : line) appendRun(out, run.text, run.attr);
    return out;
}

//============ withPrefix()-(END) ============


//============ wrapRuns()-(START) ============

/*
    wrapRuns()说明：
    1.把一组 StyledRun 按显示宽度折行（CJK 按字符断、拉丁词优先整体保留）
*/
std::vector<StyledLine> wrapRuns(const std::vector<StyledRun>& runs, int width, bool preserveIndent) {
    std::vector<StyledLine> out;
    std::vector<SChar> source;

    auto flushSource = [&]() {
        wrapSingleLine(source, width, preserveIndent, out);
        source.clear();
    };

    for (const auto& run : runs) {
        for (char32_t cp : decodeUtf8(run.text)) {
            if (cp == U'\n') {
                flushSource();
            } else if (cp == U'\r') {
                // ignore
            } else if (cp == U'\t') {
                const int count = 4;
                for (int i = 0; i < count; ++i) {
                    source.push_back({U' ', 1, run.attr});
                }
            } else {
                source.push_back({cp, charWidth(cp), run.attr});
            }
        }
    }
    flushSource();
    if (out.empty()) out.push_back(StyledLine{});
    return out;
}

//============ wrapRuns()-(END) ============


std::vector<StyledLine> renderMarkdown(const std::string& text, int width,
                                       const MarkdownStyles& styles) {
    std::vector<StyledLine> out;
    std::vector<std::string> lines;
    size_t start = 0;
    while (true) {
        size_t pos = text.find('\n', start);
        if (pos == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }

    bool inCode = false;
    for (std::string line : lines) {
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (isFence(line)) {
            inCode = !inCode;
            continue;
        }

        if (inCode) {
            StyledLine gutter = makeRun(styles.codeGutter, styles.code);
            appendWrapped(out, plainRuns(line, styles.code), width, gutter);
            continue;
        }

        const size_t indentPos = firstNonSpace(line);
        const std::string indent = line.substr(0, indentPos);
        const std::string body = line.substr(indentPos);

        if (isRule(line)) {
            out.push_back(makeRun(makeRule(styles.ruleGlyph, width, styles.rule), styles.rule));
            continue;
        }

        // Heading.
        if (!body.empty() && body[0] == '#') {
            size_t level = 0;
            while (level < body.size() && body[level] == '#') ++level;
            if (level <= 6 && (level == body.size() || body[level] == ' ' || body[level] == '\t')) {
                size_t contentStart = level;
                while (contentStart < body.size() &&
                       (body[contentStart] == ' ' || body[contentStart] == '\t')) {
                    ++contentStart;
                }
                const std::string content = indent + body.substr(contentStart);
                appendWrapped(out, inlineRuns(content, styles, styles.heading), width, StyledLine{});
                continue;
            }
        }

        // Block quote: one or more leading '>' markers.
        if (!body.empty() && body[0] == '>') {
            size_t contentStart = 0;
            while (contentStart < body.size() && body[contentStart] == '>') {
                ++contentStart;
                if (contentStart < body.size() && body[contentStart] == ' ') ++contentStart;
            }
            const std::string content = body.substr(contentStart);
            StyledLine prefix;
            appendRun(prefix, indent, styles.normal);
            appendRun(prefix, styles.codeGutter, styles.quote);
            appendWrapped(out, inlineRuns(content, styles, styles.quote), width, prefix);
            continue;
        }

        // Unordered list item.
        if (!body.empty() && (body[0] == '-' || body[0] == '*' || body[0] == '+') &&
            (body.size() == 1 || body[1] == ' ' || body[1] == '\t')) {
            size_t contentStart = 1;
            while (contentStart < body.size() &&
                   (body[contentStart] == ' ' || body[contentStart] == '\t')) {
                ++contentStart;
            }
            const std::string content = body.substr(contentStart);
            StyledLine firstPrefix;
            appendRun(firstPrefix, indent, styles.normal);
            appendRun(firstPrefix, styles.bulletGlyph, styles.bullet);
            StyledLine continuationPrefix;
            appendRun(continuationPrefix, indent, styles.normal);
            const int bulletWidth = std::max(0, textWidth(styles.bulletGlyph));
            if (bulletWidth > 0) {
                appendRun(continuationPrefix, std::string(static_cast<size_t>(bulletWidth), ' '),
                          styles.normal);
            }
            const int contentWidth = std::max(1, width - lineWidth(firstPrefix));
            const auto wrapped =
                wrapRuns(inlineRuns(content, styles, styles.normal), contentWidth, true);
            for (size_t lineIndex = 0; lineIndex < wrapped.size(); ++lineIndex) {
                out.push_back(withPrefix(wrapped[lineIndex],
                                         lineIndex == 0 ? firstPrefix : continuationPrefix));
            }
            continue;
        }

        appendWrapped(out, inlineRuns(line, styles, styles.normal), width, StyledLine{});
    }

    if (out.empty()) out.push_back(StyledLine{});
    return out;
}


//============ wrapInput()-(START) ============

/*
    wrapInput()说明：
    1.把可编辑输入按显示宽度折行，同时返回每个光标位置对应的可视行列
*/
InputWrap wrapInput(const std::u32string& text, int width) {
    InputWrap out;
    if (width < 1) width = 1;
    out.lines.emplace_back();
    out.pos.resize(text.size() + 1);
    int line = 0;
    int col = 0;
    out.pos[0] = {0, 0};

    for (size_t i = 0; i < text.size(); ++i) {
        const char32_t cp = text[i];
        if (cp == U'\n') {
            ++line;
            col = 0;
            out.lines.emplace_back();
            out.pos[i + 1] = {line, col};
            continue;
        }
        if (cp == U'\r') {
            out.pos[i + 1] = {line, col};
            continue;
        }
        if (cp == U'\t') {
            if (col > 0 && col + 2 > width) {
                ++line;
                col = 0;
                out.lines.emplace_back();
            }
            out.lines[line].push_back(U' ');
            out.lines[line].push_back(U' ');
            col += 2;
            out.pos[i + 1] = {line, col};
            continue;
        }
        const int w = charWidth(cp);
        if (col > 0 && col + w > width) {
            ++line;
            col = 0;
            out.lines.emplace_back();
        }
        out.lines[line].push_back(cp);
        col += w;
        out.pos[i + 1] = {line, col};
    }
    return out;
}

//============ wrapInput()-(END) ============


} // namespace tui
