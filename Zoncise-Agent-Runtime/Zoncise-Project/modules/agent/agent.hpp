#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 agent 模块的 AgentLoop 接口与共享状态定义，包含：

    条目类型            EntryKind / ChatEntry
    共享状态            AgentShared
    会话统计            AgentStats
    工作线程            Agent

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <atomic>                      // std::atomic
#include <cstdint>                     // uint64_t
#include <mutex>                       // std::mutex / std::lock_guard
#include <string>                      // std::string
#include <thread>                      // std::thread
#include <vector>                      // std::vector

//--------引用区---------
#include "../requests/requests.hpp"    // Requests / httplib::Client

//============ include-(END) ============


namespace agent {

//============ EntryKind-(START) ============

/*
    EntryKind说明：
    1.聊天记录的条目类型：用户/助手/思考/工具/错误/提示
*/
enum class EntryKind {
    User,Assistant,Thinking,Tool,Error,Info
};

//============ EntryKind-(END) ============


//============ ChatEntry-(START) ============

/*
    ChatEntry说明：
    1.一条聊天记录（文本以及工具调用信息）
*/
struct ChatEntry {
    EntryKind kind = EntryKind::Info;
    std::string text;
    std::string tool_name;
    std::string tool_args;
    std::string tool_result;
};

//============ ChatEntry-(END) ============


//============ AgentStatus-(START) ============

/*
    AgentStatus说明：
    1.Agent 的工作状态：空闲/等待/执行工具
*/
enum class AgentStatus {
    Idle,Waiting,RunningTool
};

//============ AgentStatus-(END) ============


//============ ProviderConfig-(START) ============

/*
    ProviderConfig说明：
    1.服务提供方配置：地址/API Key/模型
    2.thinking 预留给思考等级（当前未实现，不参与请求）
*/
struct ProviderConfig {
    std::string provider;
    std::string api_key;
    std::string model;
    std::string thinking;   // 预留：思考等级（未实现）
};

//============ ProviderConfig-(END) ============


//============ AgentStats-(START) ============

/*
    AgentStats说明：
    1.会话累计统计：轮数/步数、token 消耗、缓存命中与生成耗时
    2.由 Agent 工作线程在收到模型响应的 usage 后更新，UI 线程读取展示
*/
struct AgentStats {
    uint64_t turns = 0;             // 用户提交的轮数
    uint64_t steps = 0;             // 向模型发起的请求步数
    uint64_t prompt_tokens = 0;
    uint64_t completion_tokens = 0;
    uint64_t cached_tokens = 0;
    uint64_t total_tokens = 0;
    uint64_t context_tokens = 0;    // 最近一次请求的上下文用量（prompt + completion）
    double gen_seconds = 0.0;       // 成功响应的请求耗时累计，用于计算 tok/s
};

//============ AgentStats-(END) ============


//============ AgentShared-(START) ============

/*
    AgentShared说明：
    1.UI 线程与工作线程共享的状态：请求、记录、状态、取消标志与统计
*/
struct AgentShared {
    std::mutex mutex;
    Requests* req = nullptr;
    std::vector<ChatEntry> entries;
    AgentStatus status = AgentStatus::Idle;
    std::atomic<bool> cancel_requested{false};
    httplib::Client* active_client = nullptr;
    uint64_t version = 0;
    AgentStats stats;

    //============ addEntry()-(START) ============

    /*
        addEntry()说明：
        1.作用：追加一条聊天记录并递增版本号
    */
    void addEntry(ChatEntry entry) {
        entries.push_back(std::move(entry));
        ++version;
    }

    //============ addEntry()-(END) ============
};

//============ AgentShared-(END) ============


//============ rebuildEntriesFromRequest()-(START) ============

/*
    rebuildEntriesFromRequest()说明：
    1.按 role 与 tool_call_id 把一次会话的 messages 重建为界面聊天条目
    2.取消生成后用于回滚界面条目，使界面与会话消息保持一致
    3.调用方必须持有 AgentShared::mutex
*/
void rebuildEntriesFromRequest(const Requests& req, AgentShared& shared);

//============ rebuildEntriesFromRequest()-(END) ============


//============ Agent-(START) ============

/*
    Agent说明：
    1.持有与模型通信的工作线程；UI 线程只观察 AgentShared
    2.不负责网络/Shell 的实际执行（由工作线程完成）
*/
class Agent {
public:
    explicit Agent(AgentShared& shared);
    ~Agent();

    Agent(const Agent&) = delete;
    Agent& operator=(const Agent&) = delete;

    //============ busy()-(START) ============

    /*
        busy()说明：
        1.作用：返回工作线程是否正在运行
    */
    bool busy() const { return running_.load(); }

    //============ busy()-(END) ============

    //============ start()-(START) ============

    /*
        start()说明：
        1.作用：追加用户消息并启动一轮对话
        2.忙碌或线程无法启动时返回 false
    */
    bool start(const ProviderConfig& config, const std::string& user_text);

    //============ start()-(END) ============

    void cancel();
    void nudgeCancel();
    void reap();
    void shutdown();

private:
    //============ run()-(START) ============

    /*
        run()说明：
        1.工作线程主流程：请求模型 -> 处理工具调用 -> 写回会话
    */
    void run(ProviderConfig config, size_t user_index);

    //============ run()-(END) ============

    AgentShared& shared_;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

//============ Agent-(END) ============


} // namespace agent
