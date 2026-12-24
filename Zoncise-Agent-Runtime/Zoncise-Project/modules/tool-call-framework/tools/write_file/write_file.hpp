#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 write_file 工具接口，包含：

    写入文件             executeWriteFile(arguments)
    注册 write_file      registerWriteFile()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string

//--------引用区---------
#include "../../tools.hpp"               // ToolResult / registry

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
ToolResult executeWriteFile(const nlohmann::json& arguments, const ToolContext& context);

//============ executeWriteFile()-(END) ============


//============ registerWriteFile()-(START) ============

/*
    registerWriteFile()说明：
    1.把 executeWriteFile 注册为 registry()["write_file"]，并把 write_file 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerWriteFile()
*/
void registerWriteFile();

//============ registerWriteFile()-(END) ============

} // namespace toolcall
