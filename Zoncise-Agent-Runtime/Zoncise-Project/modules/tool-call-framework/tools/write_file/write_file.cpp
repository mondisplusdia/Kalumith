/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 write_file 工具实现，包含：

    写入文件             executeWriteFile(arguments)
    注册 write_file      registerWriteFile()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <filesystem>                  // std::filesystem
#include <fstream>                     // std::ofstream
#include <string>                      // std::string

//--------引用区---------
#include "write_file.hpp"              // executeWriteFile / registerWriteFile

//============ include-(END) ============


namespace toolcall {

//============ executeWriteFile()-(START) ============

/*
    executeWriteFile()说明：
    1.写入文件工具：arguments["path"] 为文件路径，arguments["content"] 为写入内容
       可选 "append"（bool，默认 false）；父目录不存在时会自动创建
    2.返回 ToolResult：成功时 output 报告写入字节数，失败时 error 说明原因
    3.调用方式：registry()["write_file"] 注册后由 executeTool("write_file", arguments, context) 调用
*/
ToolResult executeWriteFile(const nlohmann::json& arguments, const ToolContext& context) {
    ToolResult result{false, -1, "", ""};
    if (context.cancelled && context.cancelled->load()) {
        result.error = "write_file: cancelled";
        return result;
    }

    const std::string path =
        (arguments.is_object() && arguments.contains("path") && arguments["path"].is_string())
            ? arguments["path"].get<std::string>()
            : std::string();
    if (path.empty()) {
        result.error = "write_file: missing 'path'";
        return result;
    }
    if (!arguments.contains("content") || !arguments["content"].is_string()) {
        result.error = "write_file: missing 'content'";
        return result;
    }
    const std::string content = arguments["content"].get<std::string>();
    const bool append = arguments.contains("append") && arguments["append"].is_boolean()
                            ? arguments["append"].get<bool>()
                            : false;

    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }

    std::ofstream file(path, append ? (std::ios::out | std::ios::app) : (std::ios::out | std::ios::trunc));
    if (!file) {
        result.error = "write_file: cannot open '" + path + "' for writing";
        return result;
    }
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    file.flush();
    if (!file) {
        result.error = "write_file: write failed for '" + path + "'";
        return result;
    }
    file.close();

    result.success = true;
    result.exit_code = 0;
    result.output = "wrote " + std::to_string(content.size()) + " bytes to " + path;
    return result;
}

//============ executeWriteFile()-(END) ============


//============ registerWriteFile()-(START) ============

/*
    registerWriteFile()说明：
    1.把 executeWriteFile 注册为 registry()["write_file"]，并把 write_file 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerWriteFile()
*/
void registerWriteFile() {
    registry()["write_file"] = executeWriteFile;
    toolDefinitions().push_back({
        "write_file",
        "Write text content to a file, creating parent directories if needed.",
        nlohmann::json::parse(
            "{\"type\":\"object\",\"properties\":{"
            "\"path\":{\"type\":\"string\",\"description\":\"Path of the file to write\"},"
            "\"content\":{\"type\":\"string\",\"description\":\"Text content to write\"},"
            "\"append\":{\"type\":\"boolean\",\"description\":\"Append instead of overwriting (default false)\"}},"
            "\"required\":[\"path\",\"content\"]}")
    });
}

//============ registerWriteFile()-(END) ============

} // namespace toolcall
