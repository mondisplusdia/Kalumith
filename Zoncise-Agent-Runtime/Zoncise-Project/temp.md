## 工具层重构建议

对，而且我建议再进一步：不仅要把工具调用从 Agent Loop 中抽离，还要把**工具注册、工具调度和工具实现**拆开。

否则只是把巨大的 `agent.cpp` 变成巨大的 `tools.cpp`。😹

### 建议的目录结构

```text
modules/
├── tui/
├── agent/
│   ├── agent.cpp
│   └── agent.hpp
├── requests/
├── session/
├── tools/
│   ├── tools.cpp       # 工具注册与调度
│   ├── tools.hpp       # 统一工具接口
│   ├── bash.cpp        # Shell 执行
│   ├── filesystem.cpp  # 文件读写
│   └── disk.cpp        # 磁盘与分区操作
└── runtime/
    ├── runtime.cpp
    └── runtime.hpp
```

### 模块职责

| 模块 | 职责 |
| --- | --- |
| **Agent Loop** | 解析模型返回的 `tool_calls` |
| **Tools Dispatcher** | 工具查找、参数校验、权限检查 |
| **Bash、Filesystem、Disk** | 具体工具实现：Shell 执行、文件读写、磁盘与分区操作 |
| **Agent Runtime** | 执行身份、进程管理、权限隔离，对接 Linux Kernel |

Agent Loop 不需要知道工具怎么实现，只需要调用统一接口。

### 工具接口设计

先定义一个简单的返回结构：

```cpp
struct ToolResult {
    bool success;
    int exit_code;
    std::string output;
    std::string error;
};
```

再定义统一的工具调度接口：

```cpp
ToolResult executeTool(
    const std::string& name,
    const nlohmann::json& arguments
);
```

后续还可以引入工具注册表：

```cpp
using ToolHandler = std::function<
    ToolResult(const nlohmann::json&)>;

std::map<std::string, ToolHandler> registry;
```

新增工具时只需要注册：

```cpp
registry["bash"] = executeBash;
registry["read_file"] = readFile;
registry["list_disks"] = listDisks;
```

这样新增工具就不需要改 Agent Loop 本身。

### 注意事项

- 上述只是接口草案，正式实现还需要传入 **Agent 身份、取消信号和权限上下文**。
- 特别是分区等高风险操作，必须经过审批，不能绕过 Runtime 的权限控制。
- 高内聚、低耦合的真正体现，不在于文件数量多，而在于**新增一个功能时，需要修改的其他模块尽可能少**。
- 现阶段先抽离 `executeBash()`，保持原有行为不变；等 Runtime 做好后再替换底层执行机制。
- **别让 AI 一次性把整个工程重写了。** 🐱