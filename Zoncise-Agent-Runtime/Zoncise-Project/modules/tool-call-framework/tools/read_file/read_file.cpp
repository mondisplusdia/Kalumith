/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 read_file 工具实现，包含：

    读取文件             executeReadFile(arguments)
    注册 read_file       registerReadFile()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <cstdint>                     // int64_t
#include <fstream>                     // std::ifstream
#include <string>                      // std::string

//--------引用区---------
#include "read_file.hpp"               // executeReadFile / registerReadFile

//============ include-(END) ============


namespace toolcall {

//============ executeReadFile()-(START) ============

/*
    executeReadFile()说明：
    1.读取文件工具：arguments["path"] 为文件路径，可选 "start_line"/"end_line"（1 起，行号闭区间）
    2.返回 ToolResult：output 为文件内容（超出 512KB 会截断并追加 [output truncated]），失败时 error 说明原因
    3.调用方式：registry()["read_file"] 注册后由 executeTool("read_file", arguments, context) 调用
*/
ToolResult executeReadFile(const nlohmann::json& arguments, const ToolContext& context) {
    ToolResult result{false, -1, "", ""};
    if (context.cancelled && context.cancelled->load()) {
        result.error = "read_file: cancelled";
        return result;
    }

    const std::string path =
        (arguments.is_object() && arguments.contains("path") && arguments["path"].is_string())
            ? arguments["path"].get<std::string>()
            : std::string();
    if (path.empty()) {
        result.error = "read_file: missing 'path'";
        return result;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        result.error = "read_file: cannot open '" + path + "'";
        return result;
    }
    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    file.seekg(0, std::ios::beg);
    if (fileSize < 0) {
        result.error = "read_file: cannot determine size of '" + path + "'";
        return result;
    }

    std::string raw(static_cast<size_t>(fileSize), '\0');
    if (fileSize > 0) file.read(raw.data(), fileSize);
    if (fileSize > 0 && !file) {
        result.error = "read_file: read failed for '" + path + "'";
        return result;
    }

    int64_t startLine = 1;
    int64_t endLine = -1;
    if (arguments.contains("start_line") && arguments["start_line"].is_number_integer()) {
        startLine = arguments["start_line"].get<int64_t>();
    }
    if (arguments.contains("end_line") && arguments["end_line"].is_number_integer()) {
        endLine = arguments["end_line"].get<int64_t>();
    }
    if (startLine < 1) startLine = 1;

    const bool ranged = (startLine > 1 || endLine > 0);
    std::string content;
    if (!ranged) {
        content = raw;
    } else {
        int64_t lineNo = 1;
        size_t pos = 0;
        while (pos < raw.size()) {
            const size_t nl = raw.find('\n', pos);
            const size_t end = (nl == std::string::npos) ? raw.size() : nl;
            const size_t len = end - pos + (nl == std::string::npos ? 0 : 1);
            if (lineNo >= startLine && (endLine < 0 || lineNo <= endLine)) {
                content.append(raw, pos, len);
            }
            ++lineNo;
            pos = (nl == std::string::npos) ? raw.size() : nl + 1;
            if (endLine > 0 && lineNo > endLine) break;
        }
    }

    constexpr size_t kReadCap = 512 * 1024;
    result.success = true;
    result.exit_code = 0;
    if (content.size() > kReadCap) {
        result.output = content.substr(0, kReadCap) + "\n[output truncated]\n";
    } else {
        result.output = content;
    }
    return result;
}

//============ executeReadFile()-(END) ============


//============ registerReadFile()-(START) ============

/*
    registerReadFile()说明：
    1.把 executeReadFile 注册为 registry()["read_file"]，并把 read_file 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerReadFile()
*/
void registerReadFile() {
    registry()["read_file"] = executeReadFile;
    toolDefinitions().push_back({
        "read_file",
        "Read a text file and return its content.",
        nlohmann::json::parse(
            "{\"type\":\"object\",\"properties\":{"
            "\"path\":{\"type\":\"string\",\"description\":\"Path of the file to read\"},"
            "\"start_line\":{\"type\":\"integer\",\"description\":\"First line to read (1-based)\"},"
            "\"end_line\":{\"type\":\"integer\",\"description\":\"Last line to read (inclusive)\"}},"
            "\"required\":[\"path\"]}")
    });
}

//============ registerReadFile()-(END) ============

} // namespace toolcall
