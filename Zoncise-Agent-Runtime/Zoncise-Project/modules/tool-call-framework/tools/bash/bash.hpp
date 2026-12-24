#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 bash 工具接口，包含：

    执行命令             executeBash(arguments, context)
    注册 bash            registerBash()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string

//--------引用区---------
#include "../../tools.hpp"               // ToolResult / registry

//============ include-(END) ============


namespace toolcall {

//============ executeBash()-(START) ============

/*
    executeBash()说明：
    1.执行 bash 工具：读取 arguments["command"]，fork 子进程运行 /bin/sh -c 并收集输出
    2.返回 ToolResult：exit_code 为子进程退出码，output 为合并后的 stdout+stderr
    3.等待期间检查 context.cancelled 与 context.timeoutSeconds，超时或取消时终止整个子进程组
    4.调用方式：registry()["bash"] 注册后由 executeTool("bash", arguments, context) 调用
*/
ToolResult executeBash(const nlohmann::json& arguments, const ToolContext& context);

//============ executeBash()-(END) ============


//============ registerBash()-(START) ============

/*
    registerBash()说明：
    1.把 executeBash 注册为 registry()["bash"]，并把 bash 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerBash()
*/
void registerBash();

//============ registerBash()-(END) ============

} // namespace toolcall
