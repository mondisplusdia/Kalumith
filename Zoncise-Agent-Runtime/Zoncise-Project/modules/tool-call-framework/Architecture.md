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

还可以引入工具注册表：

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