#include "process.h"
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace pitwall {
std::string findProgram(const std::string& name) {
    const char* env = std::getenv("PATH");
    const std::string path = env ? env : "/usr/local/bin:/usr/bin:/bin";
    for (size_t a = 0; a <= path.size();) {
        size_t b = path.find(':', a); if (b == std::string::npos) b = path.size();
        const std::string f = path.substr(a, b - a) + "/" + name;
        if (b > a && !access(f.c_str(), X_OK)) return f;
        a = b + 1;
    }
    return "";
}

pid_t start(const std::vector<std::string>& command, int output) {
    const std::string exe = command.at(0).find('/') == std::string::npos ? findProgram(command[0]) : command[0];
    if (exe.empty()) return 0;
    std::vector<char*> args; for (const std::string& a : command) args.push_back(const_cast<char*>(a.c_str())); args.push_back(nullptr);
    const pid_t pid = fork();
    if (pid) return pid > 0 ? pid : 0;
    setsid();
    const int null = open("/dev/null", O_RDWR);
    dup2(null, 0); dup2(output >= 0 ? output : null, 1); dup2(null, 2);
    execv(exe.c_str(), args.data());
    _exit(127);
}

static std::string run(const std::vector<std::string>& command, pid_t& pid) {
    int p[2];
    if (pipe2(p, O_CLOEXEC)) { pid = 0; return ""; }
    pid = start(command, p[1]);
    ::close(p[1]);
    std::string out; char b[8192];
    if (pid) for (ssize_t n; (n = read(p[0], b, sizeof b)) > 0 || (n < 0 && errno == EINTR);) if (n > 0) out.append(b, size_t(n));
    ::close(p[0]);
    return out;
}
std::string output(const std::vector<std::string>& command) { pid_t pid; return run(command, pid); }

std::optional<std::string> capture(const std::vector<std::string>& command) {
    pid_t pid;
    const std::string out = run(command, pid);
    int status = -1;
    if (pid) while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return pid && WIFEXITED(status) && !WEXITSTATUS(status) ? std::optional(out) : std::nullopt;
}
}
