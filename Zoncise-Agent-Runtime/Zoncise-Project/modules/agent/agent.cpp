/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 agent 模块的 AgentLoop 工作线程实现，包含：

    归一化服务地址      normalizeEndpoint(provider)
    执行工具            executeTool(name, arguments, context)
    处理工具调用        Agent::run(config, user_index)
    启动/停止线程       Agent::start / cancel / reap / shutdown

========================================================
*/


//============ include-(START) ============

//--------系统区--------

//--------工具区--------
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <unordered_map>

//--------引用区--------
#include "agent.hpp"
#include "agent_text.hpp"
#include "../tool-call-framework/tools.hpp"
#include "../requests/requests.hpp"
#include "../session/session.hpp"

//============ include-(END) ============


namespace agent {
namespace {

constexpr int kMaxToolSteps = 24;


//============ Endpoint-(START) ============

/*
    Endpoint说明：
    1.解析后的服务地址：base 为协议+主机，path 为完整的 /chat/completions 路径
*/
struct Endpoint {
    std::string base;
    std::string path;
};

//============ Endpoint-(END) ============


//============ toLower()-(START) ============

/*
    toLower()说明：
    1.把字符串转为 ASCII 小写，用于比较协议名与地址
    2.调用方式：normalizeEndpoint() 内部调用
*/
static std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

//============ toLower()-(END) ============


//============ normalizeEndpoint()-(START) ============

/*
    normalizeEndpoint()说明：
    1.把用户填写的服务地址归一化为 base + /chat/completions 路径；由 Agent::run 调用
    2.调用方式：Agent::run 读取配置后调用 normalizeEndpoint(config.provider)
*/
Endpoint normalizeEndpoint(std::string provider) {
    provider = trimWhitespace(provider);
    if (provider.empty()) {
        throw std::runtime_error("Provider URL is empty");
    }

    if (provider.find("://") == std::string::npos) {
        const std::string lower = toLower(provider);
        const bool local = lower.rfind("localhost", 0) == 0 ||
                           lower.rfind("127.", 0) == 0 ||
                           lower.rfind("[::1]", 0) == 0;
        provider = (local ? "http://" : "https://") + provider;
    }

    const size_t schemePos = provider.find("://");
    const std::string scheme = toLower(provider.substr(0, schemePos));
    if (scheme != "http" && scheme != "https") {
        throw std::runtime_error("Provider URL must use http:// or https://");
    }
    const size_t authorityStart = schemePos + 3;
    const size_t slash = provider.find('/', authorityStart);
    const std::string authority = (slash == std::string::npos)
                                      ? provider.substr(authorityStart)
                                      : provider.substr(authorityStart, slash - authorityStart);
    if (authority.empty()) {
        throw std::runtime_error("Provider URL has no host");
    }

    std::string path = (slash == std::string::npos) ? std::string() : provider.substr(slash);
    std::string query;
    const size_t queryPos = path.find_first_of("?#");
    if (queryPos != std::string::npos) {
        query = path.substr(queryPos);
        path = path.substr(0, queryPos);
    }
    while (!path.empty() && path.back() == '/') path.pop_back();

    const std::string suffix = "/chat/completions";
    std::string fullPath;
    if (path.empty()) {
        fullPath = "/v1" + suffix;
    } else if (path.size() >= suffix.size() &&
               path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0) {
        fullPath = path;
    } else {
        fullPath = path + suffix;
    }
    fullPath += query;

    return {scheme + "://" + authority, fullPath};
}

//============ normalizeEndpoint()-(END) ============


//============ getString()-(START) ============

/*
    getString()说明：
    1.安全读取 JSON 对象的字符串字段，缺失或非字符串时返回空串；由 Agent::run / describeHttpError 调用
    2.调用方式：Agent::run 解析回复字段时调用
*/
std::string getString(const json& object, const char* key) {
    if (!object.is_object() || !object.contains(key)) return {};
    const auto& value = object[key];
    if (!value.is_string()) return {};
    return value.get<std::string>();
}

//============ getString()-(END) ============


//============ getUint()-(START) ============

/*
    getUint()说明：
    1.安全读取 JSON 对象的非负整数字段，缺失或类型不符时返回 0；由 Agent::run 解析 usage 时调用
    2.调用方式：Agent::run 统计 token 用量时调用
*/
uint64_t getUint(const json& object, const char* key) {
    if (!object.is_object() || !object.contains(key)) return 0;
    const auto& value = object[key];
    if (value.is_number_unsigned()) return value.get<uint64_t>();
    if (value.is_number_integer()) {
        const int64_t signedValue = value.get<int64_t>();
        return signedValue > 0 ? static_cast<uint64_t>(signedValue) : 0;
    }
    return 0;
}

//============ getUint()-(END) ============


//============ describeHttpError()-(START) ============

/*
    describeHttpError()说明：
    1.从非 200 响应 body 中提取错误信息，整理成 "HTTP <status>: <message>" 文本；由 Agent::run 调用
    2.调用方式：Agent::run 遇到非 200 响应时调用
*/
std::string describeHttpError(const httplib::Response& response) {
    std::string message;
    const json data = json::parse(response.body, nullptr, false);
    if (!data.is_discarded() && data.is_object()) {
        if (data.contains("error")) {
            const auto& error = data["error"];
            if (error.is_string()) {
                message = error.get<std::string>();
            } else if (error.is_object()) {
                message = getString(error, "message");
                if (message.empty()) message = getString(error, "type");
            }
        }
        if (message.empty()) message = getString(data, "message");
    }
    if (message.empty()) message = response.body;
    message = sanitizeText(message);
    message = truncateUtf8(message, 800, "...");
    std::string out = "HTTP " + std::to_string(response.status);
    if (!message.empty()) out += ": " + message;
    return out;
}

//============ describeHttpError()-(END) ============


} // namespace


//============ rebuildEntriesFromRequest()-(START) ============

/*
    rebuildEntriesFromRequest()说明：
    1.按 role 与 tool_call_id 把一次会话的 messages 重建为界面聊天条目
    2.取消生成后用于回滚界面条目，使界面与会话消息保持一致
    3.调用方必须持有 AgentShared::mutex
*/
void rebuildEntriesFromRequest(const Requests& req, AgentShared& shared) {
    shared.entries.clear();

    std::unordered_map<std::string, ToolCall> callsById;
    for (const auto& message : req.messages) {
        const std::string text = message.content.value_or("");
        if (message.role == "user") {
            ChatEntry entry;
            entry.kind = EntryKind::User;
            entry.text = text;
            shared.addEntry(std::move(entry));
        } else if (message.role == "assistant") {
            for (const auto& call : message.tool_calls) {
                if (!call.id.empty()) callsById[call.id] = call;
            }

            if (!text.empty()) {
                ChatEntry entry;
                entry.kind = EntryKind::Assistant;
                entry.text = text;
                shared.addEntry(std::move(entry));
            }
        } else if (message.role == "tool") {
            if (text.empty() && message.tool_call_id.empty()) continue;
            const std::string prefix = "[TOOL_RESULT]:";
            std::string result = text;
            if (result.rfind(prefix, 0) == 0) result = result.substr(prefix.size());

            std::string toolName;
            std::string toolArgs;
            auto it = callsById.find(message.tool_call_id);
            if (it != callsById.end()) {
                toolName = it->second.function.name;
                toolArgs = it->second.function.arguments;
            }

            ChatEntry entry;
            entry.kind = EntryKind::Tool;
            entry.tool_name = toolName;
            entry.tool_args = toolArgs;
            entry.tool_result = result;
            shared.addEntry(std::move(entry));
        }
    }
}

//============ rebuildEntriesFromRequest()-(END) ============


//============ Agent::Agent()-(START) ============

/*
    Agent::Agent()说明：
    1.构造工作线程对象并绑定共享的 AgentShared 状态
    2.调用方式：App 构造时成员初始化调用 Agent(shared_)
*/
Agent::Agent(AgentShared& shared) : shared_(shared) {}

//============ Agent::Agent()-(END) ============


//============ Agent::~Agent()-(START) ============

/*
    Agent::~Agent()说明：
    1.析构时调用 shutdown() 停止工作线程
*/
Agent::~Agent() {
    shutdown();
}

//============ Agent::~Agent()-(END) ============


//============ Agent::start()-(START) ============

/*
    Agent::start()说明：
    1.在锁内写入 model/stream、从 tool-call-framework 取工具定义填充 tools，并追加 user 消息，然后启动工作线程 run()；忙碌或线程启动失败返回 false
    2.调用方式：App::submitInput 提交用户消息后调用 agent_.start(config_, text)
*/
bool Agent::start(const ProviderConfig& config, const std::string& user_text) {
    if (running_.load()) return false;
    reap();

    size_t userIndex = 0;
    {
        std::lock_guard<std::mutex> lock(shared_.mutex);
        if (!shared_.req) return false;
        shared_.cancel_requested.store(false);
        shared_.req->model = config.model;
        shared_.req->stream = false;

        if (shared_.req->tools.empty()) {
            const json toolDefs = toolcall::getToolDefinitions();
            for (const auto& item : toolDefs) shared_.req->tools.push_back(item.get<Tool>());
        }

        Requests::Messages message;
        message.role = "user";
        message.content = user_text;
        shared_.req->messages.push_back(std::move(message));
        userIndex = shared_.req->messages.size() - 1;

        ChatEntry entry;
        entry.kind = EntryKind::User;
        entry.text = user_text;
        shared_.addEntry(std::move(entry));
        ++shared_.stats.turns;
        shared_.status = AgentStatus::Waiting;
    }

    running_.store(true);
    try {
        thread_ = std::thread([this, config, userIndex]() { run(config, userIndex); });
    } catch (...) {
        running_.store(false);
        std::lock_guard<std::mutex> lock(shared_.mutex);
        if (shared_.req && userIndex < shared_.req->messages.size()) {
            shared_.req->messages.resize(userIndex);
        }
        if (!shared_.entries.empty()) {
            shared_.entries.pop_back();
            ++shared_.version;
        }
        if (shared_.stats.turns > 0) --shared_.stats.turns;
        shared_.status = AgentStatus::Idle;
        shared_.cancel_requested.store(false);
        return false;
    }
    return true;
}

//============ Agent::start()-(END) ============


//============ Agent::run()-(START) ============

/*
    Agent::run()说明：
    1.工作线程主流程：POST /chat/completions -> 解析 tool_calls -> 执行工具 -> 以 role=tool 回传结果 -> 循环直到无工具调用；结束后保存会话
    2.调用方式：Agent::start 启动工作线程后执行 run(config, userIndex)
*/
void Agent::run(ProviderConfig config, size_t user_index) {
    bool cancelled = false;

    auto addError = [this](const std::string& message) {
        ChatEntry entry;
        entry.kind = EntryKind::Error;
        entry.text = sanitizeText(message);
        std::lock_guard<std::mutex> lock(shared_.mutex);
        shared_.addEntry(std::move(entry));
    };

    try {
        const Endpoint endpoint = normalizeEndpoint(config.provider);
        httplib::Client client(endpoint.base);
        client.set_bearer_token_auth(config.api_key);
        client.set_connection_timeout(10, 0);
        client.set_read_timeout(300, 0);
        client.set_write_timeout(30, 0);
        {
            std::lock_guard<std::mutex> lock(shared_.mutex);
            shared_.active_client = &client;
        }

        // 工具执行上下文：取消标志复用本轮的取消请求标志，超时时间可由环境变量覆盖。
        toolcall::ToolContext toolContext;
        toolContext.cancelled = &shared_.cancel_requested;
        toolContext.timeoutSeconds = 120;
        if (const char* env = std::getenv("ZONCISE_TOOL_TIMEOUT")) {
            char* end = nullptr;
            const long value = std::strtol(env, &end, 10);
            if (end && end != env && value > 0) {
                toolContext.timeoutSeconds = static_cast<int>(std::min<long>(value, 3600));
            }
        }

        for (int step = 0;; ++step) {
            if (step >= kMaxToolSteps) {
                addError("Too many tool steps; stopping this turn.");
                break;
            }
            if (shared_.cancel_requested.load()) {
                cancelled = true;
                break;
            }

            {
                std::lock_guard<std::mutex> lock(shared_.mutex);
                if (!shared_.req) break;
                shared_.req->model = config.model;
                shared_.req->stream = false;
                shared_.status = AgentStatus::Waiting;
                ++shared_.stats.steps;
            }

            std::string payload;
            {
                std::lock_guard<std::mutex> lock(shared_.mutex);
                if (!shared_.req) break;
                const json body = *shared_.req;
                payload = body.dump(-1, ' ', false, json::error_handler_t::replace);
            }

            if (shared_.cancel_requested.load()) {
                cancelled = true;
                break;
            }

            const auto requestStart = std::chrono::steady_clock::now();
            auto response = client.Post(endpoint.path.c_str(), payload, "application/json");
            const double requestSeconds = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - requestStart).count();
            if (shared_.cancel_requested.load()) {
                cancelled = true;
                break;
            }
            if (!response) {
                addError(std::string("POST failed: ") + httplib::to_string(response.error()));
                break;
            }
            if (response->status != 200) {
                addError(describeHttpError(*response));
                break;
            }

            const json data = json::parse(response->body, nullptr, false);
            if (data.is_discarded() || !data.is_object() ||
                !data.contains("choices") || !data["choices"].is_array() ||
                data["choices"].empty()) {
                addError("Invalid response from provider");
                break;
            }
            const json& choice = data["choices"][0];
            if (!choice.is_object() || !choice.contains("message") ||
                !choice["message"].is_object()) {
                addError("Invalid response from provider");
                break;
            }
            const json& message = choice["message"];

            {
                uint64_t promptTokens = 0;
                uint64_t completionTokens = 0;
                uint64_t totalTokens = 0;
                uint64_t cachedTokens = 0;
                if (data.contains("usage") && data["usage"].is_object()) {
                    const json& usage = data["usage"];
                    promptTokens = getUint(usage, "prompt_tokens");
                    completionTokens = getUint(usage, "completion_tokens");
                    totalTokens = getUint(usage, "total_tokens");
                    cachedTokens = getUint(usage, "prompt_cache_hit_tokens");
                    if (cachedTokens == 0 && usage.contains("prompt_tokens_details") &&
                        usage["prompt_tokens_details"].is_object()) {
                        cachedTokens = getUint(usage["prompt_tokens_details"], "cached_tokens");
                    }
                }
                std::lock_guard<std::mutex> lock(shared_.mutex);
                shared_.stats.gen_seconds += requestSeconds;
                if (promptTokens > 0 || completionTokens > 0 || totalTokens > 0) {
                    shared_.stats.prompt_tokens += promptTokens;
                    shared_.stats.completion_tokens += completionTokens;
                    shared_.stats.total_tokens +=
                        totalTokens > 0 ? totalTokens : promptTokens + completionTokens;
                    shared_.stats.cached_tokens += cachedTokens;
                    shared_.stats.context_tokens = promptTokens + completionTokens;
                }
            }

            std::string thinking = sanitizeText(getString(message, "reasoning_content"));
            std::string answer = sanitizeText(getString(message, "content"));

            if (!thinking.empty()) {
                ChatEntry entry;
                entry.kind = EntryKind::Thinking;
                entry.text = thinking;
                std::lock_guard<std::mutex> lock(shared_.mutex);
                shared_.addEntry(std::move(entry));
            }

            std::vector<ToolCall> toolCalls;
            if (message.contains("tool_calls") && message["tool_calls"].is_array()) {
                for (const auto& item : message["tool_calls"]) toolCalls.push_back(item.get<ToolCall>());
            }
            std::string prose = trimWhitespace(answer);

            if (!toolCalls.empty()) {
                std::vector<json> parsedArgs;
                parsedArgs.reserve(toolCalls.size());
                bool invalid = false;
                for (const auto& call : toolCalls) {
                    json args = json::object();
                    if (!call.function.arguments.empty()) {
                        args = json::parse(call.function.arguments, nullptr, false);
                        if (args.is_discarded() || !args.is_object()) {
                            addError("The model returned an invalid tool call.");
                            invalid = true;
                            break;
                        }
                    }
                    parsedArgs.push_back(std::move(args));
                }
                if (invalid) break;

                {
                    std::lock_guard<std::mutex> lock(shared_.mutex);
                    if (!shared_.req) break;
                    Requests::Messages assistant = Requests::Messages::nullContent("assistant");
                    assistant.tool_calls = toolCalls;
                    if (!prose.empty()) assistant.content = prose;
                    shared_.req->messages.push_back(std::move(assistant));
                }

                if (!prose.empty()) {
                    ChatEntry entry;
                    entry.kind = EntryKind::Assistant;
                    entry.text = prose;
                    std::lock_guard<std::mutex> lock(shared_.mutex);
                    shared_.addEntry(std::move(entry));
                }

                {
                    std::lock_guard<std::mutex> lock(shared_.mutex);
                    shared_.status = AgentStatus::RunningTool;
                }

                for (size_t callIndex = 0; callIndex < toolCalls.size(); ++callIndex) {
                    if (shared_.cancel_requested.load()) {
                        cancelled = true;
                        break;
                    }
                    const auto& call = toolCalls[callIndex];
                    const std::string toolName = call.function.name;
                    const std::string toolArgs = parsedArgs[callIndex].dump();
                    const toolcall::ToolResult toolResult =
                        toolcall::executeTool(toolName, parsedArgs[callIndex], toolContext);
                    if (shared_.cancel_requested.load()) {
                        cancelled = true;
                        break;
                    }
                    std::string result = sanitizeText(toolcall::formatToolResult(toolResult));

                    {
                        std::lock_guard<std::mutex> lock(shared_.mutex);
                        if (!shared_.req) break;
                        Requests::Messages toolMessage;
                        toolMessage.role = "tool";
                        toolMessage.content = result;
                        toolMessage.tool_call_id = call.id;
                        shared_.req->messages.push_back(std::move(toolMessage));

                        ChatEntry entry;
                        entry.kind = EntryKind::Tool;
                        entry.tool_name = toolName;
                        entry.tool_args = toolArgs;
                        entry.tool_result = result;
                        shared_.addEntry(std::move(entry));
                    }
                }
                if (cancelled) break;
                continue;
            }

            answer = sanitizeText(answer);
            {
                std::lock_guard<std::mutex> lock(shared_.mutex);
                if (!shared_.req) break;
                Requests::Messages assistant;
                assistant.role = "assistant";
                assistant.content = answer;
                shared_.req->messages.push_back(std::move(assistant));

                ChatEntry entry;
                entry.kind = EntryKind::Assistant;
                entry.text = answer;
                shared_.addEntry(std::move(entry));
            }
            break;
        }
    } catch (const std::exception& error) {
        addError(std::string("Agent error: ") + error.what());
    } catch (...) {
        addError("Agent error: unknown exception");
    }

    try {
        Requests snapshot;
        bool hasSnapshot = false;
        {
            std::lock_guard<std::mutex> lock(shared_.mutex);
            shared_.active_client = nullptr;
            if (cancelled && shared_.req) {
                auto& messages = shared_.req->messages;
                if (user_index + 1 < messages.size()) {
                    messages.resize(user_index + 1);
                }
                // Drop entries already produced by the cancelled turn so the UI matches the rolled-back messages.
                rebuildEntriesFromRequest(*shared_.req, shared_);
            }
            shared_.status = AgentStatus::Idle;
            shared_.cancel_requested.store(false);
            if (shared_.req) {
                // 在锁外写盘，避免 UI 线程绘制时被文件 IO 阻塞。
                snapshot = *shared_.req;
                hasSnapshot = true;
            }
        }
        if (hasSnapshot) save_session(snapshot);
    } catch (...) {
        // Never let session persistence errors kill the worker thread.
    }

    running_.store(false);
}

//============ Agent::run()-(END) ============


//============ Agent::cancel()-(START) ============

/*
    Agent::cancel()说明：
    1.设置 cancel_requested 标志并停止当前 HTTP 请求，请求取消当前生成
    2.调用方式：App 请求取消时通过 agent_.cancel() 调用
*/
void Agent::cancel() {
    shared_.cancel_requested.store(true);
    nudgeCancel();
}

//============ Agent::cancel()-(END) ============


//============ Agent::nudgeCancel()-(START) ============

/*
    Agent::nudgeCancel()说明：
    1.在锁内调用 active_client->stop() 中断正在进行的请求
    2.调用方式：Agent::cancel 与 App 定时轮询中调用
*/
void Agent::nudgeCancel() {
    std::lock_guard<std::mutex> lock(shared_.mutex);
    if (shared_.active_client) {
        shared_.active_client->stop();
    }
}

//============ Agent::nudgeCancel()-(END) ============


//============ Agent::reap()-(START) ============

/*
    Agent::reap()说明：
    1.如果工作线程已结束，join 回收线程
    2.调用方式：App::run 每帧与 Agent::start 开始时调用
*/
void Agent::reap() {
    if (!running_.load() && thread_.joinable()) {
        thread_.join();
    }
}

//============ Agent::reap()-(END) ============


//============ Agent::shutdown()-(START) ============

/*
    Agent::shutdown()说明：
    1.取消请求并等待工作线程退出，最后调用 reap()
    2.调用方式：Agent 析构与 App 退出时调用
*/
void Agent::shutdown() {
    if (running_.load()) {
        shared_.cancel_requested.store(true);
        while (running_.load()) {
            nudgeCancel();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    reap();
}

//============ Agent::shutdown()-(END) ============


} // namespace agent
