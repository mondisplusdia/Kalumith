/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 session 模块的会话持久化实现，包含：

    保存会话             save_session(req)
    读取会话             load_session(req)
    列出会话             list_sessions()
    会话元信息            list_session_infos()
    切换/新建会话         load_session_path / start_new_session
    当前会话路径         current_session_path()

========================================================
*/


//============ include-(START) ============

//--------系统区--------
#include <sys/stat.h>                  // mkdir / stat
#include <sys/types.h>                 // mode_t
#include <unistd.h>                    // getpid
#include <stdexcept>

//--------工具区--------
#include <algorithm>                   // std::sort
#include <chrono>                      // std::chrono
#include <cstdio>                      // std::rename
#include <cstdlib>                     // std::getenv
#include <ctime>                       // std::time / std::localtime
#include <random>                      // std::mt19937_64 / std::uniform_int_distribution
#include <filesystem>                  // std::filesystem
#include <fstream>                     // std::ofstream / std::ifstream
#include <iomanip>                     // std::setw / std::setfill
#include <iostream>                    // std::cerr
#include <sstream>                     // std::ostringstream
#include <vector>                      // std::vector
#include <string>                      // std::string

//--------引用区---------
#include "session.hpp"                 // save_session / load_session / list_sessions

//============ include-(END) ============


namespace {

//============ sessionsDir()-(START) ============

/*
    sessionsDir()说明：
    1.返回 ~/.zoncise/sessions/ 目录路径；优先使用 $HOME，缺失时退回到 /tmp
*/
std::string sessionsDir(){
    const char* home=std::getenv("HOME");
    std::string base=(home&&*home)?home:"/tmp";
    return base+"/.zoncise/sessions";
}

//============ sessionsDir()-(END) ============


//============ ensureSessionsDir()-(START) ============

/*
    ensureSessionsDir()说明：
    1.递归创建 ~/.zoncise/sessions/（用 std::filesystem 的 create_directories）
*/
void ensureSessionsDir(const std::string& dir){
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
}

//============ ensureSessionsDir()-(END) ============


//============ makeUuid()-(START) ============

/*
    makeUuid()说明：
    1.生成随机 v4 UUID 字符串（8-4-4-4-12），用于会话文件名
*/
static std::string makeUuid(){
    std::ifstream uuid_file("/proc/sys/kernel/random/uuid");
    std::string uuid;

    if(!(uuid_file >> uuid)){
        throw std::runtime_error("UUID generation failed");
    }

    return uuid;
}

//============ makeUuid()-(END) ============


//============ dateStamp()-(START) ============

/*
    dateStamp()说明：
    1.返回本地日期字符串 YYYY/MM/DD，用于会话文件名
*/
std::string dateStamp(){
    const std::time_t now=std::time(nullptr);
    std::tm tm_buf{};
    localtime_r(&now,&tm_buf);
    std::ostringstream out;
    out<<std::put_time(&tm_buf,"%Y/%m/%d");
    return out.str();
}

//============ dateStamp()-(END) ============


//============ sessionFileKey()-(START) ============

/*
    sessionFileKey()说明：
    1.保存当前进程正在使用的会话文件路径（首次 save 时生成）
    2.ZONCISE_SESSION 环境变量存在时优先使用它
*/
std::string& sessionFileKey(){
    static std::string path;
    return path;
}

//============ sessionFileKey()-(END) ============


//============ makeSessionPath()-(START) ============

/*
    makeSessionPath()说明：
    1.生成会话文件路径：~/.zoncise/sessions/session-<uuid>-<YYYY-MM-DD>.json
    2.日期中的 / 在文件名中实际写成 -（文件名不能含 /）
*/
std::string makeSessionPath(const std::string& dir){
    const std::string date=dateStamp();
    std::string safeDate;
    safeDate.reserve(date.size());
    for(char c:date) safeDate.push_back(c=='/'?'-':c);
    return dir+"/session-"+makeUuid()+"-"+safeDate+".json";
}

//============ makeSessionPath()-(END) ============


//============ newestSessionFile()-(START) ============

/*
    newestSessionFile()说明：
    1.在目录下筛选 session-*.json，返回修改时间最新的文件路径（没有则返回空串）
*/
std::string newestSessionFile(const std::string& dir){
    std::error_code ec;
    std::filesystem::directory_iterator it(dir,ec), end;
    if(ec) return {};
    std::string best;
    std::filesystem::file_time_type bestTime{};
    for(;it!=end;++it){
        if(it->is_regular_file(ec)){
            const std::string name=it->path().filename().string();
            if(name.rfind("session-",0)!=0) continue;
            if(it->path().extension()!=".json") continue;
            const auto t=it->last_write_time(ec);
            if(ec) continue;
            if(best.empty()||t>bestTime){
                best=it->path().string();
                bestTime=t;
            }
        }
    }
    return best;
}

//============ newestSessionFile()-(END) ============


//============ utf8Clip()-(START) ============

/*
    utf8Clip()说明：
    1.按字节上限截取 UTF-8 字符串，并退回到完整码点边界，避免产生半个字符
*/
std::string utf8Clip(const std::string& text, size_t maxBytes) {
    if (text.size() <= maxBytes) return text;
    size_t cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) --cut;
    return text.substr(0, cut);
}

//============ utf8Clip()-(END) ============


//============ sessionTitle()-(START) ============

/*
    sessionTitle()说明：
    1.读取会话 JSON，取第一条用户消息作为标题，折叠空白并限制长度
*/
std::string sessionTitle(const std::string& path) {
    std::ifstream file(path);
    if (!file) return {};
    json data;
    try {
        file >> data;
    } catch (...) {
        return {};
    }
    if (!data.is_object() || !data.contains("messages") || !data["messages"].is_array()) {
        return {};
    }
    for (const auto& item : data["messages"]) {
        if (!item.is_object() || !item.contains("role") || item["role"] != "user") continue;
        if (!item.contains("content") || !item["content"].is_string()) continue;
        const std::string raw = item["content"].get<std::string>();
        std::string collapsed;
        collapsed.reserve(raw.size());
        bool pendingSpace = false;
        for (char c : raw) {
            if (c == '\n' || c == '\r' || c == '\t' || c == ' ') {
                if (!collapsed.empty()) pendingSpace = true;
                continue;
            }
            if (pendingSpace) {
                collapsed.push_back(' ');
                pendingSpace = false;
            }
            collapsed.push_back(c);
        }
        if (!collapsed.empty()) return utf8Clip(collapsed, 160);
    }
    return {};
}

//============ sessionTitle()-(END) ============

} // namespace



//============ save_session()-(START) ============

/*
    save_session()说明：
    1.把 Requests 序列化为 JSON 并写入 ~/.zoncise/sessions/session-<uuid>-<YYYY-MM-DD>.json（4 空格缩进）
    2.第一次保存时生成/读取当前会话文件；后续调用写入同一文件
    3.调用方式：Agent 每轮结束与 App::clearSession 中调用 save_session(req)
*/
void save_session(const Requests& req){
    const std::string dir=sessionsDir();
    ensureSessionsDir(dir);

    std::string& path=sessionFileKey();
    if(path.empty()){
        if(const char* env=std::getenv("ZONCISE_SESSION")){
            path=env;
        }else{
            path=makeSessionPath(dir);
        }
    }

    // 先写临时文件再原子 rename，避免进程中断留下半截 JSON。
    const std::string tempPath=path+".tmp."+std::to_string(getpid());
    std::ofstream session_file(tempPath);
    if(!session_file){
        std::cerr<<"[error] Session save failed: "<<tempPath<<std::endl;
        return;
    }
    json data=req;
    session_file<<data.dump(4);
    session_file.flush();
    const bool written=static_cast<bool>(session_file);
    session_file.close();
    if(!written){
        std::cerr<<"[error] Session save failed: "<<tempPath<<std::endl;
        std::error_code ec;
        std::filesystem::remove(tempPath,ec);
        return;
    }
    std::error_code ec;
    std::filesystem::rename(tempPath,path,ec);
    if(ec){
        std::cerr<<"[error] Session save failed: "<<path<<" ("<<ec.message()<<")"<<std::endl;
        std::filesystem::remove(tempPath,ec);
    }
}

//============ save_session()-(END) ============


//============ load_session()-(START) ============

/*
    load_session()说明：
    1.从 ~/.zoncise/sessions/ 中选择会话文件读取：优先环境变量 ZONCISE_SESSION；否则取最新修改的文件
    2.解析失败时备份为 .bak 并按空会话处理
    3.调用方式：tui::run 启动时调用 load_session(request)
*/
void load_session(Requests& req){
    const std::string dir=sessionsDir();
    std::string path;
    if(const char* env=std::getenv("ZONCISE_SESSION")){
        path=env;
    }else{
        path=newestSessionFile(dir);
    }
    if(path.empty()) return;

    std::ifstream session_file(path);
    if(!session_file) return;

    json data;
    try{
        session_file>>data;
    } catch(const json::parse_error& e) {
        std::cerr<<"[warn] "<<path<<" 无法打开,按空会话处理"<<std::endl;
        session_file.close();
        const std::string backup=path+".bak";
        std::error_code ec; std::filesystem::rename(path,backup,ec);
        return;
    }

    try{
        Requests loaded=data.get<Requests>();
        req.messages=std::move(loaded.messages);
        sessionFileKey()=path;
    } catch(const json::exception& e) {
        std::cerr<<"[warn] "<<path<<" 非法格式,无法解析,按空会话处理"<<std::endl;
        const std::string backup=path+".bak";
        std::error_code ec; std::filesystem::rename(path,backup,ec);
        return;
    }
}

//============ load_session()-(END) ============


//============ list_sessions()-(START) ============

/*
    list_sessions()说明：
    1.列出 ~/.zoncise/sessions/ 下所有 session-*.json 文件的完整路径，按修改时间从新到旧排序
    2.调用方式：多对话记忆选择会话时调用 list_sessions()
*/
std::vector<std::string> list_sessions(){
    const std::string dir=sessionsDir();
    std::vector<std::pair<std::filesystem::file_time_type,std::string>> items;
    std::error_code ec;
    std::filesystem::directory_iterator it(dir,ec), end;
    if(!ec){
        for(;it!=end;++it){
            if(!it->is_regular_file(ec)) continue;
            const std::string name=it->path().filename().string();
            if(name.rfind("session-",0)!=0||it->path().extension()!=".json") continue;
            const auto t=it->last_write_time(ec);
            if(ec) continue;
            items.emplace_back(t,it->path().string());
        }
    }
    std::sort(items.begin(),items.end(),
              [](const auto& a,const auto& b){return a.first>b.first;});
    std::vector<std::string> out;
    out.reserve(items.size());
    for(auto& item:items) out.push_back(std::move(item.second));
    return out;
}

//============ list_sessions()-(END) ============


//============ list_session_infos()-(START) ============

/*
    list_session_infos()说明：
    1.列出 ~/.zoncise/sessions/ 下的会话文件及其标题/修改时间，按修改时间从新到旧排序
    2.调用方式：TUI 刷新会话侧栏时调用 list_session_infos()
*/
std::vector<SessionInfo> list_session_infos(){
    const std::string dir=sessionsDir();
    std::vector<SessionInfo> items;
    std::error_code ec;
    std::filesystem::directory_iterator it(dir,ec), end;
    if(ec) return items;

    for(;it!=end;++it){
        if(!it->is_regular_file(ec)) continue;
        const std::string name=it->path().filename().string();
        if(name.rfind("session-",0)!=0||it->path().extension()!=".json") continue;
        const std::string path=it->path().string();
        long long modified=0;
        struct stat st{};
        if(::stat(path.c_str(),&st)==0) modified=static_cast<long long>(st.st_mtime);
        items.push_back({path,sessionTitle(path),modified});
    }

    std::sort(items.begin(),items.end(),
              [](const SessionInfo& a,const SessionInfo& b){return a.modified>b.modified;});
    return items;
}

//============ list_session_infos()-(END) ============


//============ load_session_path()-(START) ============

/*
    load_session_path()说明：
    1.读取指定路径的会话文件到 req，并把该路径记为当前会话文件；失败返回 false
    2.调用方式：会话侧栏选择某个会话时调用 load_session_path(path, req)
*/
bool load_session_path(const std::string& path, Requests& req){
    std::ifstream session_file(path);
    if(!session_file) return false;

    json data;
    try{
        session_file>>data;
    } catch(...) {
        return false;
    }

    try{
        Requests loaded=data.get<Requests>();
        req.messages=std::move(loaded.messages);
        sessionFileKey()=path;
        return true;
    } catch(...) {
        return false;
    }
}

//============ load_session_path()-(END) ============


//============ current_session_path()-(START) ============

/*
    current_session_path()说明：
    1.返回当前进程正在使用的会话文件路径（尚未保存时为空串）
    2.调用方式：TUI 高亮当前会话时调用 current_session_path()
*/
std::string current_session_path(){
    return sessionFileKey();
}

//============ current_session_path()-(END) ============


//============ start_new_session()-(START) ============

/*
    start_new_session()说明：
    1.清除当前会话文件记录，使下一次 save_session 生成新的会话文件
    2.调用方式：新建会话时调用 start_new_session()
*/
void start_new_session(){
    sessionFileKey().clear();
}

//============ start_new_session()-(END) ============


//============ delete_session()-(START) ============

/*
    delete_session()说明：
    1.删除 ~/.zoncise/sessions/ 下的指定会话文件；只允许删除该目录中的 session-*.json
    2.调用方式：会话管理器删除选中会话时调用 delete_session(path)
*/
bool delete_session(const std::string& path){
    const std::string dir=sessionsDir();
    const std::filesystem::path target(path);
    const std::string filename=target.filename().string();
    if(filename.rfind("session-",0)!=0||target.extension()!=".json") return false;

    // 用真实父目录做约束，避免删除会话目录之外的文件（符号链接本身会被 remove）。
    std::error_code ec;
    const std::filesystem::path canonDir=
        std::filesystem::weakly_canonical(std::filesystem::path(dir),ec);
    if(ec) return false;
    ec.clear();
    const std::filesystem::path canonParent=
        std::filesystem::weakly_canonical(target.parent_path(),ec);
    if(ec||canonParent!=canonDir) return false;

    return std::filesystem::remove(target,ec);
}

//============ delete_session()-(END) ============
