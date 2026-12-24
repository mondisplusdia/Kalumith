/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是主程序入口，包含：

    设置 locale          std::setlocale(LC_ALL, "")
    切换工作区           chdir(~/zoncise-harness)
    忽略 SIGPIPE          std::signal(SIGPIPE, SIG_IGN)
    组装系统提示词        system_prompt = self_info + tools_set
    启动 TUI             tui::run(system_prompt)

========================================================
*/


//============ include-(START) ============

//--------系统区--------
#include <unistd.h>                    // chdir / getenv

//--------工具区--------
#include <clocale>                     // std::setlocale / LC_ALL
#include <csignal>                     // std::signal / SIGPIPE / SIG_IGN
#include <cstdlib>                     // std::getenv
#include <cstdio>                      // fprintf / stderr
#include <filesystem>                  // std::filesystem
#include <string>                      // std::string

//--------引用区--------
#include "modules/tui/tui.hpp"         // tui::run

//============ include-(END) ============


//============ main()-(START) ============

/*
    main()说明：
    1.程序入口：设置 UTF-8 locale、创建工作区 ~/zoncise-harness 并 chdir 进入、拼接系统提示词，再调用 tui::run(system_prompt) 启动终端界面
*/
int main(){
    // ncursesw needs the locale before it initializes.
    std::setlocale(LC_ALL, "");
    // 取消请求时会关闭正在使用的连接；忽略 SIGPIPE，避免进程被直接终止。
    std::signal(SIGPIPE, SIG_IGN);

    // 工作区目录：~/zoncise-harness（不存在则创建），并切换为进程当前目录。
    const char* home = std::getenv("HOME");
    const std::filesystem::path workspace =
        std::filesystem::path(home && *home ? home : "/tmp") / "zoncise-harness";
    std::error_code ec;
    std::filesystem::create_directories(workspace, ec);
    if (chdir(workspace.c_str()) != 0) {
        std::fprintf(stderr, "[error] Failed to enter workspace: %s\n", workspace.c_str());
        return 1;
    }

    std::string self_info="You are a helpful assistant that runs in an agent harness named Zoncise.\n";
    //std::string tools_set=tools_list_gen();
    std::string tools_set="You can call the provided tools to work on this Linux machine: bash runs shell commands, "
                          "read_file reads text files (optionally a line range), and write_file writes text files "
                          "(creating parent directories when needed).";
    tools_set += "\n";

    //后续支持
    // std::string current_time;
    // std::string soul_md;
    // std::string agents_md;

    std::string system_prompt=self_info+tools_set;
    return tui::run(system_prompt);
}

//============ main()-(END) ============
