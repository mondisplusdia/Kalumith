#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 模块的工具调度接口，包含：

    工具返回结构        ToolResult
    工具处理函数        ToolHandler
    工具定义结构        ToolDefinition
    统一调度入口        executeTool(name, arguments, context)
    工具注册表          registry()
    工具定义列表        toolDefinitions() / getToolDefinitions()
    结果格式化          formatToolResult(result)

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <atomic>                      // std::atomic
#include <functional>                  // std::function
#include <map>                         // std::map
#include <string>                      // std::string
#include <vector>                      // std::vector

//--------引用区---------
#include "../../dependencies/nlohmann/json.hpp"    // nlohmann::json

//============ include-(END) ============


namespace toolcall {

//============ ToolResult-(START) ============

/*
    ToolResult说明：
    1.统一的工具执行返回结构：是否成功、退出码、标准输出与错误信息
    2.调用方式：每个工具处理函数的返回值，executeTool 原样返回
*/
struct ToolResult {
    bool success;
    int exit_code;
    std::string output;
    std::string error;
};

//============ ToolResult-(END) ============


//============ ToolContext-(START) ============

/*
    ToolContext说明：
    1.一次工具调用的执行上下文：取消标志与超时时间
    2.cancelled 由 Agent 指向共享的取消标志，工具在阻塞等待时轮询它
    3.调用方式：Agent Loop 构造后传给 executeTool(name, arguments, context)
*/
struct ToolContext {
    const std::atomic<bool>* cancelled = nullptr;
    int timeoutSeconds = 120;
};

//============ ToolContext-(END) ============


//============ ToolHandler-(START) ============

/*
    ToolHandler说明：
    1.工具处理函数类型：接收工具 arguments（JSON 对象）与执行上下文，返回 ToolResult
    2.调用方式：注册到 registry 后由 executeTool 按工具名调用
*/
using ToolHandler = std::function<ToolResult(const nlohmann::json&, const ToolContext&)>;

//============ ToolHandler-(END) ============


//============ ToolDefinition-(START) ============

/*
    ToolDefinition说明：
    1.OpenAI 风格的 function 工具定义：名称、描述与 JSON Schema 参数
    2.调用方式：由 registerBuiltinTools 填充到 toolDefinitions()，getToolDefinitions() 导出给 Agent
*/
struct ToolDefinition {
    std::string name;
    std::string description;
    nlohmann::json parameters;     // JSON Schema 对象
};

//============ ToolDefinition-(END) ============


//============ executeTool()-(START) ============

/*
    executeTool()说明：
    1.统一的工具调度入口：按 name 在 registry 中查找处理函数并执行
    2.未注册的工具返回 success=false 的 ToolResult
    3.调用方式：Agent Loop 解析出 tool_calls 后对每个调用执行 executeTool(name, arguments, context)
*/
ToolResult executeTool(const std::string& name, const nlohmann::json& arguments,
                       const ToolContext& context);

//============ executeTool()-(END) ============


//============ registry()-(START) ============

/*
    registry()说明：
    1.返回工具注册表：工具名 -> ToolHandler
    2.新增工具时在注册处写入 registry()["name"] = handler 即可，无需改 Agent Loop
    3.调用方式：工具注册函数调用 registry() 取出表并注册
*/
std::map<std::string, ToolHandler>& registry();

//============ registry()-(END) ============


//============ toolDefinitions()-(START) ============

/*
    toolDefinitions()说明：
    1.返回工具定义列表：每个可调用工具的 name / description / parameters
    2.新增工具时在注册处 push_back 一条 ToolDefinition，无需改 Agent Loop
    3.调用方式：工具注册函数调用 toolDefinitions() 并追加定义
*/
std::vector<ToolDefinition>& toolDefinitions();

//============ toolDefinitions()-(END) ============


//============ getToolDefinitions()-(START) ============

/*
    getToolDefinitions()说明：
    1.把 toolDefinitions() 转成服务端可用的 OpenAI tools JSON 数组
       元素为 {"type":"function","function":{"name":...,"description":...,"parameters":{...}}}
    2.每次调用会先确保内置工具已注册
    3.调用方式：Agent 发请求前调用 getToolDefinitions() 填充 requests.tools，不关心具体有哪些工具
*/
nlohmann::json getToolDefinitions();

//============ getToolDefinitions()-(END) ============


//============ formatToolResult()-(START) ============

/*
    formatToolResult()说明：
    1.把 ToolResult 格式化为写入 role=tool 消息的文本：成功取 output，失败取 error，
       非零退出码追加 "[exit code N]"
    2.调用方式：Agent Loop 执行完 executeTool 后调用 formatToolResult(result) 生成 tool 消息内容
*/
std::string formatToolResult(const ToolResult& result);

//============ formatToolResult()-(END) ============


//============ registerBuiltinTools()-(START) ============

/*
    registerBuiltinTools()说明：
    1.把内置工具（当前为 bash）注册到 registry 与 toolDefinitions，重复调用不会重复注册
    2.新增工具：新增 tools/<name>.cpp 并在本函数的注册列表中加一行 registerXxx()
    3.调用方式：Agent 启动前、getToolDefinitions() / executeTool() 首次调用时自动确保已注册
*/
void registerBuiltinTools();

//============ registerBuiltinTools()-(END) ============

} // namespace toolcall
