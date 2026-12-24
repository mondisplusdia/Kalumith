#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 read_file 工具接口，包含：

    读取文件             executeReadFile(arguments)
    注册 read_file       registerReadFile()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string

//--------引用区---------
#include "../../tools.hpp"               // ToolResult / registry

//============ include-(END) ============


namespace toolcall {

//============ executeReadFile()-(START) ============

/*
    executeReadFile()说明：
    1.读取文件工具：arguments["path"] 为文件路径，可选 "start_line"/"end_line"（1 起，行号闭区间）
    2.返回 ToolResult：output 为文件内容（超出 512KB 会截断并追加 [output truncated]），失败时 error 说明原因
    3.调用方式：registry()["read_file"] 注册后由 executeTool("read_file", arguments, context) 调用
*/
ToolResult executeReadFile(const nlohmann::json& arguments, const ToolContext& context);

//============ executeReadFile()-(END) ============


//============ registerReadFile()-(START) ============

/*
    registerReadFile()说明：
    1.把 executeReadFile 注册为 registry()["read_file"]，并把 read_file 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerReadFile()
*/
void registerReadFile();

//============ registerReadFile()-(END) ============

} // namespace toolcall
