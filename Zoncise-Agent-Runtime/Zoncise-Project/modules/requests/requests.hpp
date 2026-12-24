#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 requests 模块的请求数据结构与 OpenAI 兼容格式定义，包含：

    工具结构            FunctionCall / ToolCall / Tool / Requests
    JSON 序列化          to_json / from_json
    请求构建            Requests::request_builder()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <optional>
#include <string>
#include <vector>

//--------引用区--------
#include "dependencies/cpp-httplib/httplib.h"
#include "dependencies/nlohmann/json.hpp"

//============ include-(END) ============


using json=nlohmann::json;


//============ FunctionCall-(START) ============

/*
    FunctionCall说明：
    1.OpenAI function 对象：name/arguments（传输格式），description/parameters 仅用于工具定义
*/
struct FunctionCall {
    std::string name;
    std::string arguments;      // JSON text of the arguments (OpenAI wire format)
    std::string description;    // tool definition only
    std::string parameters;     // tool definition only: JSON text of the parameter schema
};

//============ FunctionCall-(END) ============


//============ to_json()-(START) ============

/*
    to_json()说明：
    1.把对象序列化为 OpenAI JSON 格式；供 json(...) 及序列化调用
*/
inline void to_json(json& j, const FunctionCall& f) {
    j = json::object();
    if (!f.name.empty()) j["name"] = f.name;
    if (!f.description.empty()) j["description"] = f.description;
    if (!f.parameters.empty()) {
        json parsed = json::parse(f.parameters, nullptr, false);
        j["parameters"] = parsed.is_discarded() ? json::object() : parsed;
    }
    if (!f.arguments.empty()) j["arguments"] = f.arguments;
}

//============ to_json()-(END) ============


//============ from_json()-(START) ============

/*
    from_json()说明：
    1.把 OpenAI JSON 解析回对应对象（兼容 arguments 为对象、content 为分片数组等旧格式）
*/
inline void from_json(const json& j, FunctionCall& f) {
    f = FunctionCall{};
    if (j.is_string()) { f.arguments = j.get<std::string>(); return; }
    if (!j.is_object()) return;
    if (j.contains("name") && j["name"].is_string()) f.name = j["name"].get<std::string>();
    if (j.contains("description") && j["description"].is_string())
        f.description = j["description"].get<std::string>();
    if (j.contains("parameters") && !j["parameters"].is_null())
        f.parameters = j["parameters"].dump();
    if (j.contains("arguments")) {
        const auto& a = j["arguments"];
        if (a.is_string()) f.arguments = a.get<std::string>();
        else if (!a.is_null()) f.arguments = a.dump();
    }
}

//============ from_json()-(END) ============


//============ ToolCall-(START) ============

/*
    ToolCall说明：
    1.OpenAI 回复 tool_calls 数组的一项：id、type、function
*/
struct ToolCall {
    std::string id;
    std::string type = "function";
    FunctionCall function;
};

//============ ToolCall-(END) ============


//============ to_json()-(START) ============

/*
    to_json()说明：
    1.ToolCall 序列化为 OpenAI tool_calls 元素（id/type/function）
    2.调用方式：json(toolCall) 或 tool_calls 数组序列化时调用
*/
inline void to_json(json& j, const ToolCall& t) {
    j = json::object();
    if (!t.id.empty()) j["id"] = t.id;
    if (!t.type.empty()) j["type"] = t.type;
    j["function"] = t.function;
}

//============ to_json()-(END) ============


//============ from_json()-(START) ============

/*
    from_json()说明：
    1.OpenAI tool_calls 元素解析回 ToolCall
    2.调用方式：json.get<ToolCall>() 或 tool_calls 数组反序列化时调用
*/
inline void from_json(const json& j, ToolCall& t) {
    t = ToolCall{};
    if (!j.is_object()) return;
    if (j.contains("id") && j["id"].is_string()) t.id = j["id"].get<std::string>();
    if (j.contains("type") && j["type"].is_string()) t.type = j["type"].get<std::string>();
    if (j.contains("function")) t.function = j["function"].get<FunctionCall>();
}

//============ from_json()-(END) ============


//============ Tool-(START) ============

/*
    Tool说明：
    1.OpenAI 请求 tools 数组的一项：{"type":"function","function":{...}}
*/
class Tool {
public:
    std::string type = "function";
    FunctionCall function;
};

//============ Tool-(END) ============


;


//============ to_json()-(START) ============

/*
    to_json()说明：
    1.Tool 序列化为 OpenAI tools 元素（type/function）
    2.调用方式：json(tool) 或 Requests::tools 序列化时调用
*/
inline void to_json(json& j, const Tool& t) {
    j = json::object();
    if (!t.type.empty()) j["type"] = t.type;
    j["function"] = t.function;
}

//============ to_json()-(END) ============


//============ from_json()-(START) ============

/*
    from_json()说明：
    1.OpenAI tools 元素解析回 Tool
    2.调用方式：json.get<Tool>() 或 Requests::tools 反序列化时调用
*/
inline void from_json(const json& j, Tool& t) {
    t = Tool{};
    if (!j.is_object()) return;
    if (j.contains("type") && j["type"].is_string()) t.type = j["type"].get<std::string>();
    if (j.contains("function")) t.function = j["function"].get<FunctionCall>();
}

//============ from_json()-(END) ============


struct Requests;

inline void to_json(json& j, const Requests& r);
inline void from_json(const json& j, Requests& r);


//============ Requests-(START) ============

/*
    Requests说明：
    1.一次 /v1/chat/completions 请求及持久化会话：model、messages、tools、stream
*/
struct Requests{
public:
    struct Messages{
        std::string role;
        std::optional<std::string> content;
        std::vector<ToolCall> tool_calls;
        std::string tool_call_id;

        Messages() = default;
        Messages(const char* r, const char* c) : role(r ? r : ""), content(std::string(c ? c : "")) {}
        Messages(std::string r, std::string c) : role(std::move(r)), content(std::move(c)) {}
        Messages(std::string r, std::string tc_id, std::vector<ToolCall> tc)
            : role(std::move(r)), tool_calls(std::move(tc)), tool_call_id(std::move(tc_id)) {}
        static Messages nullContent(std::string r) {
            Messages m;
            m.role = std::move(r);
            return m;
        }
    };

    std::string model;
    std::vector<Messages> messages;
    std::vector<Tool> tools;
    bool stream = false;

    json request_builder(std::string mess, std::string model_id, bool stream_flag){
        model = model_id;
        stream = stream_flag;
        messages.push_back({"user", std::move(mess)});
        json out;
        to_json(out, *this);
        return out;
    }
};

//============ Requests-(END) ============


;


//============ to_json()-(START) ============

/*
    to_json()说明：
    1.Messages 序列化为 OpenAI chat message；content 为空时写 null，tool_calls/tool_call_id 仅在非空时输出
    2.调用方式：json(messages) 或 Requests 序列化时逐条调用
*/
inline void to_json(json& j, const Requests::Messages& m) {
    j = json::object();
    j["role"] = m.role;
    if (m.content.has_value()) j["content"] = *m.content;
    else j["content"] = nullptr;
    if (!m.tool_calls.empty()) j["tool_calls"] = m.tool_calls;
    if (!m.tool_call_id.empty()) j["tool_call_id"] = m.tool_call_id;
}

//============ to_json()-(END) ============


//============ from_json()-(START) ============

/*
    from_json()说明：
    1.OpenAI chat message 解析回 Messages（兼容 content 为字符串或分片数组）
    2.调用方式：json.get<Messages>() 或 session 加载时逐条调用
*/
inline void from_json(const json& j, Requests::Messages& m) {
    m = Requests::Messages{};
    if (!j.is_object()) return;
    if (j.contains("role") && j["role"].is_string()) m.role = j["role"].get<std::string>();
    if (j.contains("content")) {
        const auto& c = j["content"];
        if (c.is_string()) m.content = c.get<std::string>();
        else if (c.is_array()) {
            std::string text;
            for (const auto& part : c) {
                if (part.is_object() && part.contains("text") && part["text"].is_string())
                    text += part["text"].get<std::string>();
            }
            m.content = std::move(text);
        }
    }
    if (j.contains("tool_calls") && j["tool_calls"].is_array())
        for (const auto& item : j["tool_calls"]) m.tool_calls.push_back(item.get<ToolCall>());
    if (j.contains("tool_call_id") && j["tool_call_id"].is_string())
        m.tool_call_id = j["tool_call_id"].get<std::string>();
}

//============ from_json()-(END) ============


//============ to_json()-(START) ============

/*
    to_json()说明：
    1.Requests 序列化为请求 JSON（model/messages/tools/stream）
    2.调用方式：json(req) 或 request_builder() 返回请求体时调用
*/
inline void to_json(json& j, const Requests& r) {
    j = json::object();
    j["model"] = r.model;
    j["messages"] = r.messages;
    if (!r.tools.empty()) j["tools"] = r.tools;
    j["stream"] = r.stream;
}

//============ to_json()-(END) ============


//============ from_json()-(START) ============

/*
    from_json()说明：
    1.请求/会话 JSON 解析回 Requests
    2.调用方式：json.get<Requests>() 或 load_session() 读取 session.json 时调用
*/
inline void from_json(const json& j, Requests& r) {
    r = Requests{};
    if (!j.is_object()) return;
    if (j.contains("model") && j["model"].is_string()) r.model = j["model"].get<std::string>();
    if (j.contains("messages") && j["messages"].is_array())
        for (const auto& item : j["messages"]) r.messages.push_back(item.get<Requests::Messages>());
    if (j.contains("tools") && j["tools"].is_array())
        for (const auto& item : j["tools"]) r.tools.push_back(item.get<Tool>());
    if (j.contains("stream") && j["stream"].is_boolean()) r.stream = j["stream"].get<bool>();
}

//============ from_json()-(END) ============
