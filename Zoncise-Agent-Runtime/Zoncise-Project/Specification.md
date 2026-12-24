# 这是Zoncise Project的工程规范

## 1.每个源代码文件必须包含**文件说明**，格式： 
```cpp
/*
========================================================
    Created by mondisplusdia at 11/12/2026.
    这是主程序入口，包含：

    判断用哪个后端	 makeBackend("codex")
    选择监听端口     startWeb(&server, 8080, ...)
    怎么跑主循环	 while(true) serveOnce(&server)

========================================================
*/
```

### 1.1 署名规则（强制）

`Created by` 后面必须是**真实的作者**，不许冒名：

| 谁写的 | 署名格式 | 例子 |
|---|---|---|
| 人 | `Created by mondisplusdia` | `Created by mondisplusdia at 11/12/2026.` |
| AI | `Created by <模型id> (AI)` | `Created by deepseek-v4-flash (AI) at 11/12/2026.` |

**理由**：半年后回看，必须一眼分清「这段是我写的，我敢改」和「这段是 AI 生成的，我要重新审」。
混在一起会让「严禁 AI 写核心代码」这条规则形同虚设——**因为无法验证**。

**模型 id 用实际运行时的标识，不要伪造。** 不知道就写 `unknown-ai`，不要写 `gpt-4`、`claude` 之类

## /2.每个源文件**预处理部分**必须包含**文件说明**，格式： 
```cpp
//============ include-(START) ============

//--------工具区--------
#include <iostream>                    // std::cout
#include <csignal>                     // signal / SIGPIPE / SIG_IGN
#include <memory>                      // std::unique_ptr

//--------引用区---------
#include "app/backend.h"               // app::Backend（抽象接口）
#include "app/codex/codex_backend.h"   // app::CodexBackend（具体实现）
#include "app/web/server.h"            // app::WebServer / startWeb / serveOnce

//============ include-(END) ============
```

## /3.每个函数/结构体/类（对象）必须做到这个标准：
```cpp
//============ function()-(START) ============

/*
    function()说明：
    1.这里可以加入多个后端支持（例如dah,agy等）
    2.作用：根据后端名字匹配，选择相应的后端
    3.完整流程：
*/
void function(<Typename> arg){
    //TODO:xxx
    return;
}

//============ makeBackend()-(END) ============
```

## 3.每个部分之间分隔：**2个空行**（默认）和 **3个空行**（大节）

```cpp
// ---- 大节之间：3 个空行 ----




//============ fnA()-(START) ============
void fnA() {
    step1();

    // ---- 函数内小节：1 个空行 ----

    step2();
}
//============ fnA()-(END) ============



//============ fnB()-(START) ============
```

| 档位 | 空行数 | 用在哪 |
|---|---|---|
| 默认 | **1** | 普通语句之间、函数内小节 |
| 大节 | **3** | 顶层函数之间（`END)` 和下一个 `START)` 之间） |

