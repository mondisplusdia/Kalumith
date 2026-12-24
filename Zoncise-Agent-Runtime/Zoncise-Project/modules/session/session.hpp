#pragma once

/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 session 模块的会话持久化接口，包含：

    保存会话             save_session(req)
    读取会话             load_session(req)
    列出会话             list_sessions()
    会话元信息            SessionInfo / list_session_infos()
    切换/新建会话         load_session_path(path, req) / start_new_session()
    删除会话             delete_session(path)
    当前会话路径         current_session_path()

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string
#include <vector>                      // std::vector

//--------引用区---------
#include "../requests/requests.hpp"    // Requests

//============ include-(END) ============


//============ save_session()-(START) ============

/*
    save_session()说明：
    1.把 Requests 序列化为 JSON 并写入 ~/.zoncise/sessions/session-<uuid>-<YYYY-MM-DD>.json（4 空格缩进）
    2.第一次保存时生成/读取当前会话文件；后续调用写入同一文件
    3.调用方式：Agent 每轮结束与 App::clearSession 中调用 save_session(req)
*/
void save_session(const Requests& req);

//============ save_session()-(END) ============


//============ load_session()-(START) ============

/*
    load_session()说明：
    1.从 ~/.zoncise/sessions/ 中选择会话文件读取：优先环境变量 ZONCISE_SESSION；否则取最新修改的文件
    2.解析失败时备份为 .bak 并按空会话处理
    3.调用方式：tui::run 启动时调用 load_session(request)
*/
void load_session(Requests& req);

//============ load_session()-(END) ============


//============ list_sessions()-(START) ============

/*
    list_sessions()说明：
    1.列出 ~/.zoncise/sessions/ 下所有 session-*.json 文件的完整路径，按修改时间从新到旧排序
    2.调用方式：多对话记忆选择会话时调用 list_sessions()
*/
std::vector<std::string> list_sessions();

//============ list_sessions()-(END) ============


//============ SessionInfo-(START) ============

/*
    SessionInfo说明：
    1.会话侧栏使用的一条会话元信息：文件路径、标题（首条用户消息摘要）与修改时间
*/
struct SessionInfo {
    std::string path;
    std::string title;
    long long modified = 0;         // epoch 秒
};

//============ SessionInfo-(END) ============


//============ list_session_infos()-(START) ============

/*
    list_session_infos()说明：
    1.列出 ~/.zoncise/sessions/ 下的会话文件及其标题/修改时间，按修改时间从新到旧排序
    2.调用方式：TUI 刷新会话侧栏时调用 list_session_infos()
*/
std::vector<SessionInfo> list_session_infos();

//============ list_session_infos()-(END) ============


//============ load_session_path()-(START) ============

/*
    load_session_path()说明：
    1.读取指定路径的会话文件到 req，并把该路径记为当前会话文件；失败返回 false
    2.调用方式：会话侧栏选择某个会话时调用 load_session_path(path, req)
*/
bool load_session_path(const std::string& path, Requests& req);

//============ load_session_path()-(END) ============


//============ current_session_path()-(START) ============

/*
    current_session_path()说明：
    1.返回当前进程正在使用的会话文件路径（尚未保存时为空串）
    2.调用方式：TUI 高亮当前会话时调用 current_session_path()
*/
std::string current_session_path();

//============ current_session_path()-(END) ============


//============ start_new_session()-(START) ============

/*
    start_new_session()说明：
    1.清除当前会话文件记录，使下一次 save_session 生成新的会话文件
    2.调用方式：新建会话时调用 start_new_session()
*/
void start_new_session();

//============ start_new_session()-(END) ============


//============ delete_session()-(START) ============

/*
    delete_session()说明：
    1.删除 ~/.zoncise/sessions/ 下的指定会话文件；只允许删除该目录中的 session-*.json
    2.调用方式：会话管理器删除选中会话时调用 delete_session(path)
*/
bool delete_session(const std::string& path);

//============ delete_session()-(END) ============
