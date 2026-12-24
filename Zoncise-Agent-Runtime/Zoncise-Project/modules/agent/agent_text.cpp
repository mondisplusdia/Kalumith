/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 agent 模块自用的文本清洗工具实现，包含：

    UTF-8 编解码          decodeUtf8 / encodeUtf8
    宽度计算            textWidth
    截断与裁剪            trimWhitespace / sanitizeText / truncateUtf8

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <cwchar>                      // wcwidth

//--------引用区---------
#include "agent_text.hpp"              // agent 文本工具声明

//============ include-(END) ============


namespace agent {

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
    1.把单个码点编码为 UTF-8 字符串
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
    1.把码点序列编码为 UTF-8 字符串
*/
std::string encodeUtf8(const std::u32string& text) {
    std::string out;
    out.reserve(text.size() * 2);
    for (char32_t cp : text) out += encodeUtf8(cp);
    return out;
}

//============ encodeUtf8()-(END) ============


//============ textWidth()-(START) ============

/*
    textWidth()说明：
    1.计算 UTF-8 字符串在终端中的显示宽度（CJK 宽字符为 2）
*/
int textWidth(const std::string& text) {
    int width = 0;
    for (char32_t cp : decodeUtf8(text)) {
        if (cp == 0) continue;
        if (cp < 0x20 || cp == 0x7F) continue;
        int w = wcwidth(static_cast<wchar_t>(cp));
        width += w < 0 ? 1 : w;
    }
    return width;
}

//============ textWidth()-(END) ============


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
    1.清洗文本：保留换行/制表符，移除其他控制字符，供模型输出/工具输出使用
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
        int cw = 0;
        if (cp == 0) cw = 0;
        else if (cp < 0x20 || cp == 0x7F) cw = 0;
        else {
            int w = wcwidth(static_cast<wchar_t>(cp));
            cw = w < 0 ? 1 : w;
        }
        if (width + cw > limit) break;
        out += encodeUtf8(cp);
        width += cw;
    }
    out += suffix;
    return out;
}

//============ truncateUtf8()-(END) ============

} // namespace agent
