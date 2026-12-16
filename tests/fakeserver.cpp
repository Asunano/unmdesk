#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
void sleepMs(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

std::string envOr(const char *name, const char *fallback)
{
    const char *value = std::getenv(name);
    return value ? std::string(value) : std::string(fallback);
}

void recordArgs(int argc, char **argv)
{
    const std::string path = envOr("UNMDESK_FAKE_ARGS_FILE", "");
    if (path.empty())
        return;
    std::FILE *f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    for (int i = 1; i < argc; ++i) {
        std::fputs(argv[i], f);
        std::fputc('\n', f);
    }
    std::fclose(f);
}
} // namespace

// 测试替身：通过 UNMDESK_FAKE_MODE 控制行为（stay / noready / exit0 / exit3 / crash）。
int main(int argc, char **argv)
{
    const std::string mode = envOr("UNMDESK_FAKE_MODE", "stay");
    if (mode == "exit0") {
        std::fputs("normal exit\n", stderr);
        std::fflush(stderr);
        return 0;
    }
    if (mode == "exit3") {
        std::fputs("config rejected\n", stderr);
        std::fflush(stderr);
        return 3;
    }
    if (mode == "crash") {
#ifdef _WIN32
        TerminateProcess(GetCurrentProcess(), 3);
        return 3;
#else
        std::raise(SIGKILL);
        return 0;
#endif
    }

    recordArgs(argc, argv);
    std::fputs("fake server started\n", stderr);
    std::fflush(stderr);
    // 故意把一个行拆成两次写入，验证 ServerManager 的行缓冲
    std::fputs("partial ", stderr);
    std::fflush(stderr);
    sleepMs(120);
    std::fputs("line\n", stderr);
    std::fputs("\xE4\xB8\xAD\xE6\x96\x87\xE6\x97\xA5\xE5\xBF\x97\n", stderr); // “中文日志” UTF-8
    std::fflush(stderr);
    if (mode != "noready") {
        // 与上游 logger 的就绪日志一致，ServerManager 以此确认已开始监听
        std::fputs("INFO: (app) HTTP Server running @ http://127.0.0.1:23332\n", stderr);
        std::fflush(stderr);
    }
    for (;;)
        sleepMs(50);
}
