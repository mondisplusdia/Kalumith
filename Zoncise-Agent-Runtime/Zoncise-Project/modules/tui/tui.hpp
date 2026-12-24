#pragma once

/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 tui 模块的界面入口接口，包含：

    启动界面            run(system_prompt)

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#include <string>                      // std::string

//============ include-(END) ============


namespace tui {

//============ run()-(START) ============

/*
    run()说明：
    1.初始化 locale 与 TUI，加载会话并注入系统提示词，然后构造 App 运行主循环
*/
int run(const std::string& system_prompt);

//============ run()-(END) ============

} // namespace tui
