/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的工具调度实现，包含：

    统一调度入口        executeTool(name, arguments, context)
    工具注册表          registry()
    工具定义列表        toolDefinitions() / getToolDefinitions()
    结果格式化          formatToolResult(result)
    注册内置工具        registerBuiltinTools()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <map>                         // std::map
#include <string>                      // std::string
#include <vector>                      // std::vector

//--------引用区---------
#include "tools.hpp"                   // ToolResult / ToolHandler / ToolDefinition / registry
#include "tools/bash/bash.hpp"          // registerBash
#include "tools/read_file/read_file.hpp"    // registerReadFile
#include "tools/write_file/write_file.hpp"  // registerWriteFile

//============ include-(END) ============


namespace toolcall {

//============ registry()-(START) ============

/*
    registry()说明：
    1.返回工具注册表：工具名 -> ToolHandler
    2.新增工具时在注册处写入 registry()["name"] = handler 即可，无需改 Agent Loop
    3.调用方式：工具注册函数调用 registry() 取出表并注册
*/
std::map<std::string, ToolHandler>& registry() {
    static std::map<std::string, ToolHandler> table;
    return table;
}

//============ registry()-(END) ============


//============ toolDefinitions()-(START) ============

/*
    toolDefinitions()说明：
    1.返回工具定义列表：每个可调用工具的 name / description / parameters
    2.新增工具时在注册处 push_back 一条 ToolDefinition，无需改 Agent Loop
    3.调用方式：工具注册函数调用 toolDefinitions() 并追加定义
*/
std::vector<ToolDefinition>& toolDefinitions() {
    static std::vector<ToolDefinition> defs;
    return defs;
}

//============ toolDefinitions()-(END) ============


//============ getToolDefinitions()-(START) ============

/*
    getToolDefinitions()说明：
    1.把 toolDefinitions() 转成服务端可用的 OpenAI tools JSON 数组
       元素为 {"type":"function","function":{"name":...,"description":...,"parameters":{...}}}
    2.每次调用会先确保内置工具已注册
    3.调用方式：Agent 发请求前调用 getToolDefinitions() 填充 requests.tools，不关心具体有哪些工具
*/
nlohmann::json getToolDefinitions() {
    registerBuiltinTools();
    nlohmann::json tools = nlohmann::json::array();
    for (const auto& def : toolDefinitions()) {
        nlohmann::json item;
        item["type"] = "function";
        item["function"]["name"] = def.name;
        item["function"]["description"] = def.description;
        item["function"]["parameters"] = def.parameters.is_object() ? def.parameters : nlohmann::json::object();
        tools.push_back(std::move(item));
    }
    return tools;
}

//============ getToolDefinitions()-(END) ============


//============ formatToolResult()-(START) ============

/*
    formatToolResult()说明：
    1.把 ToolResult 格式化为写入 role=tool 消息的文本：成功取 output，失败取 error，
       非零退出码追加 "[exit code N]"
    2.调用方式：Agent Loop 执行完 executeTool 后调用 formatToolResult(result) 生成 tool 消息内容
*/
std::string formatToolResult(const ToolResult& result) {
    const std::string base = result.success ? result.output : result.error;
    if (result.exit_code != 0 && result.exit_code != -1) {
        return base + "\n[exit code " + std::to_string(result.exit_code) + "]";
    }
    return base;
}

//============ formatToolResult()-(END) ============


//============ registerBuiltinTools()-(START) ============

/*
    registerBuiltinTools()说明：
    1.把内置工具（bash、read_file、write_file）注册到 registry 与 toolDefinitions，重复调用不会重复注册
    2.新增工具：新增 tools/<name>.cpp 并在本函数的注册列表中加一行 registerXxx()
    3.调用方式：Agent 启动前、getToolDefinitions() / executeTool() 首次调用时自动确保已注册
*/
void registerBuiltinTools() {
    static bool registered = false;
    if (registered) return;
    registered = true;
    registerBash();
    registerReadFile();
    registerWriteFile();
}

//============ registerBuiltinTools()-(END) ============


//============ executeTool()-(START) ============

/*
    executeTool()说明：
    1.统一的工具调度入口：按 name 在 registry 中查找处理函数并执行
    2.未注册的工具返回 success=false 的 ToolResult
    3.调用方式：Agent Loop 解析出 tool_calls 后对每个调用执行 executeTool(name, arguments, context)
*/
ToolResult executeTool(const std::string& name, const nlohmann::json& arguments,
                       const ToolContext& context) {
    registerBuiltinTools();
    auto& table = registry();
    auto it = table.find(name);
    if (it == table.end()) {
        ToolResult result;
        result.success = false;
        result.exit_code = -1;
        result.error = "Unknown tool: " + name;
        return result;
    }
    return it->second(arguments, context);
}

//============ executeTool()-(END) ============

} // namespace toolcall
