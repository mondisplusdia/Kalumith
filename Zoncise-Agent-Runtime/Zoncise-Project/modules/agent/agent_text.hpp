#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 agent 模块自用的文本清洗工具接口，包含：

    UTF-8 编解码          decodeUtf8 / encodeUtf8
    宽度计算            textWidth
    截断与裁剪            trimWhitespace / sanitizeText / truncateUtf8

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string
#include <vector>                      // std::vector

//============ include-(END) ============


namespace agent {

//============ decodeUtf8()-(START) ============

/*
    decodeUtf8()说明：
    1.把 UTF-8 字符串解码为 Unicode 码点数组（非法字节替换为 U+FFFD）
*/
std::vector<char32_t> decodeUtf8(const std::string& text);

//============ decodeUtf8()-(END) ============


//============ encodeUtf8()-(START) ============

/*
    encodeUtf8()说明：
    1.把单个码点或码点序列编码为 UTF-8 字符串
*/
std::string encodeUtf8(char32_t cp);
std::string encodeUtf8(const std::u32string& text);

//============ encodeUtf8()-(END) ============


//============ textWidth()-(START) ============

/*
    textWidth()说明：
    1.计算 UTF-8 字符串在终端中的显示宽度
*/
int textWidth(const std::string& text);

//============ textWidth()-(END) ============


//============ trimWhitespace()-(START) ============

/*
    trimWhitespace()说明：
    1.去掉字符串首尾空白（空格、制表符、换行、回车）
*/
std::string trimWhitespace(const std::string& text);

//============ trimWhitespace()-(END) ============


//============ sanitizeText()-(START) ============

/*
    sanitizeText()说明：
    1.清洗文本：规范化换行并移除控制字符，供模型输出/工具输出使用
*/
std::string sanitizeText(const std::string& text);

//============ sanitizeText()-(END) ============


//============ truncateUtf8()-(START) ============

/*
    truncateUtf8()说明：
    1.把字符串截断到不超过 maxWidth 显示宽度，超出时追加省略号
*/
std::string truncateUtf8(const std::string& text, int maxWidth, const std::string& ellipsis = "…");

//============ truncateUtf8()-(END) ============

} // namespace agent
