/*
========================================================
    Created by mondisplusdia at 13/12/2026.
    这是 tool-call-framework 的 bash 工具实现，包含：

    执行命令             executeBash(arguments, context)
    注册 bash            registerBash()

========================================================
*/


//============ include-(START) ============

//--------系统区--------
#include <fcntl.h>                     // open / fcntl / O_NONBLOCK
#include <poll.h>                      // poll / pollfd / POLLIN
#include <sys/types.h>                 // pid_t
#include <sys/wait.h>                  // waitpid / WIFEXITED / WEXITSTATUS / WIFSIGNALED / WTERMSIG
#include <unistd.h>                    // fork / pipe / dup2 / read / close / setpgid / execl / _exit

//--------工具区--------
#include <algorithm>                   // std::min
#include <cerrno>                      // errno
#include <chrono>                      // std::chrono::steady_clock
#include <csignal>                     // kill / SIGTERM / SIGKILL
#include <cstring>                     // std::strerror
#include <string>                      // std::string

//--------引用区---------
#include "bash.hpp"                    // executeBash / registerBash

//============ include-(END) ============


namespace toolcall {

//============ executeBash()-(START) ============

/*
    executeBash()说明：
    1.执行 bash 工具：读取 arguments["command"]，fork 子进程运行 /bin/sh -c 并收集输出
    2.返回 ToolResult：exit_code 为子进程退出码，output 为合并后的 stdout+stderr
    3.等待期间检查 context.cancelled 与 context.timeoutSeconds；取消或超时会终止子进程组
    4.调用方式：registry()["bash"] 注册后由 executeTool("bash", arguments, context) 调用
*/
ToolResult executeBash(const nlohmann::json& arguments, const ToolContext& context) {
    ToolResult result;
    result.success = false;
    result.exit_code = -1;

    if (context.cancelled && context.cancelled->load()) {
        result.error = "bash: cancelled";
        return result;
    }

    const std::string command =
        (arguments.is_object() && arguments.contains("command") && arguments["command"].is_string())
            ? arguments["command"].get<std::string>()
            : std::string();
    if (command.empty()) {
        result.error = "Tool call has an empty command";
        return result;
    }

    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0) {
        result.error = std::string("Failed to create pipe: ") + std::strerror(errno);
        return result;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        result.error = std::string("Failed to fork: ") + std::strerror(errno);
        close(pipefd[0]);
        close(pipefd[1]);
        return result;
    }

    if (pid == 0) {
        setpgid(0, 0);
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            if (devnull != STDIN_FILENO) close(devnull);
        }
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        execl("/bin/sh", "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }

    close(pipefd[1]);
    setpgid(pid, pid);
    const int flags = fcntl(pipefd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);

    constexpr size_t kOutputCap = 512 * 1024;
    std::string output;
    output.reserve(4096);
    bool truncated = false;
    bool eof = false;
    bool childExited = false;
    bool cancelled = false;
    bool timedOut = false;
    int status = 0;
    char buffer[4096];
    const int timeoutSeconds = context.timeoutSeconds > 0 ? context.timeoutSeconds : 120;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);

    while (!eof) {
        if (context.cancelled && context.cancelled->load()) {
            cancelled = true;
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            timedOut = true;
            break;
        }

        struct pollfd pfd;
        pfd.fd = pipefd[0];
        pfd.events = POLLIN;
        pfd.revents = 0;
        const int pollResult = poll(&pfd, 1, childExited ? 0 : 100);
        if (pollResult > 0) {
            for (;;) {
                const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
                if (n > 0) {
                    if (output.size() < kOutputCap) {
                        const size_t take = std::min(static_cast<size_t>(n), kOutputCap - output.size());
                        output.append(buffer, take);
                        if (take < static_cast<size_t>(n)) truncated = true;
                    } else {
                        truncated = true;
                    }
                } else if (n == 0) {
                    eof = true;
                    break;
                } else {
                    if (errno == EINTR) continue;
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        if (childExited) eof = true;
                        break;
                    }
                    eof = true;
                    break;
                }
            }
        } else if (pollResult == 0) {
            if (childExited) eof = true;
        } else if (errno != EINTR) {
            eof = true;
        }

        if (!childExited) {
            pid_t waited = 0;
            do {
                waited = waitpid(pid, &status, WNOHANG);
            } while (waited < 0 && errno == EINTR);
            if (waited == pid) childExited = true;
        }
    }

    close(pipefd[0]);
    if (cancelled || timedOut) {
        // 子进程是进程组组长，负 pid 可以连同子 shell 的后代一起结束。
        ::kill(-pid, SIGKILL);
        ::kill(pid, SIGKILL);
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        childExited = true;
    }
    if (!childExited) {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        childExited = true;
    }

    result.output = output;
    if (truncated) result.output += "\n[output truncated]";
    if (cancelled) {
        result.error = "bash: cancelled";
        return result;
    }
    if (timedOut) {
        result.error = "bash: timed out after " + std::to_string(timeoutSeconds) + "s";
        return result;
    }
    if (childExited) {
        if (WIFEXITED(status)) {
            result.exit_code = WEXITSTATUS(status);
            result.success = (result.exit_code == 0);
        } else if (WIFSIGNALED(status)) {
            result.exit_code = 128 + WTERMSIG(status);
            result.error = "Terminated by signal " + std::to_string(WTERMSIG(status));
        }
    } else {
        result.error = "Command did not exit";
    }
    return result;
}

//============ executeBash()-(END) ============


//============ registerBash()-(START) ============

/*
    registerBash()说明：
    1.把 executeBash 注册为 registry()["bash"]，并把 bash 工具定义追加到 toolDefinitions()
    2.调用方式：registerBuiltinTools() 内调用 registerBash()
*/
void registerBash() {
    registry()["bash"] = executeBash;
    toolDefinitions().push_back({
        "bash",
        "Run a shell command and return its output.",
        nlohmann::json::parse(
            "{\"type\":\"object\",\"properties\":{\"command\":{\"type\":\"string\","
            "\"description\":\"The shell command to execute\"}},\"required\":[\"command\"]}")
    });
}

//============ registerBash()-(END) ============

} // namespace toolcall
