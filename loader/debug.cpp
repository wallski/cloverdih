#include "debug.h"

#include <windows.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

namespace Debug {

namespace {

    constexpr const char* kPrefix = "[cloverdih] ";
    constexpr const char* kFilterTag = "[cloverdih]";
    constexpr size_t kFilterTagLen = 11;
    constexpr const char* kReset = "\x1b[0m";
    constexpr const char* kTag = "\x1b[38;2;120;180;255m";
    constexpr const char* kRed = "\x1b[38;2;255;110;105m";
    constexpr const char* kDim = "\x1b[38;2;150;150;158m";

    std::mutex g_writeLock;
    bool g_console = false;
    bool g_started = false;

    std::atomic<bool> g_running{ false };
    std::thread g_reader;
    HANDLE g_readyEvent = nullptr;
    HANDLE g_dataEvent = nullptr;
    HANDLE g_mapping = nullptr;
    void* g_view = nullptr;
    SIZE_T g_viewSize = 0;

    struct DebugBuffer {
        DWORD pid;
        char data[4092];
    };

    void Emit(const char* line)
    {
        if (!g_console || !line)
        {
            return;
        }

        std::lock_guard<std::mutex> guard(g_writeLock);

        const bool isError = std::strstr(line, "ERROR") != nullptr;
        const char* body = isError ? kRed : kReset;
        const size_t prefixLen = std::strlen(kPrefix);

        fputs(kTag, stdout);

        if (std::strncmp(line, kPrefix, prefixLen) == 0)
        {
            fputs(kPrefix, stdout);
            fputs(body, stdout);
            fputs(line + prefixLen, stdout);
        }
        else
        {
            fputs(body, stdout);
            fputs(line, stdout);
        }

        const size_t len = std::strlen(line);
        if (len == 0 || line[len - 1] != '\n')
        {
            fputs("\n", stdout);
        }

        fputs(kReset, stdout);
        fflush(stdout);
    }

    void ReaderLoop()
    {
        auto* buffer = static_cast<DebugBuffer*>(g_view);
        if (!buffer)
        {
            return;
        }

        const SIZE_T maxData = (g_viewSize > sizeof(DWORD)) ? (g_viewSize - sizeof(DWORD)) : 0;
        if (maxData < 2)
        {
            return;
        }

        SetEvent(g_readyEvent);

        while (g_running)
        {
            if (WaitForSingleObject(g_dataEvent, 200) != WAIT_OBJECT_0)
            {
                continue;
            }
            if (!g_running)
            {
                break;
            }

            SIZE_T limit = maxData;
            if (limit >= sizeof(char[1024]))
            {
                limit = sizeof(char[1024]) - 1;
            }

            char copy[1024] = {};
            SIZE_T index = 0;
            for (; index < limit; ++index)
            {
                const char value = buffer->data[index];
                if (value == '\0')
                {
                    break;
                }
                copy[index] = value;
            }
            copy[index] = '\0';

            if (std::strncmp(copy, kFilterTag, kFilterTagLen) == 0)
            {
                Emit(copy);
            }
            SetEvent(g_readyEvent);
        }
    }

    void StartListener()
    {
        if (g_started)
        {
            return;
        }

        g_readyEvent = CreateEventW(nullptr, FALSE, FALSE, L"DBWIN_BUFFER_READY");
        g_dataEvent = CreateEventW(nullptr, FALSE, FALSE, L"DBWIN_DATA_READY");
        g_mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
            0, 4096, L"DBWIN_BUFFER");

        if (!g_readyEvent || !g_dataEvent || !g_mapping)
        {
            Emit("[cloverdih] debug: capture unavailable\n");
            return;
        }

        g_view = MapViewOfFile(g_mapping, FILE_MAP_READ, 0, 0, 0);
        if (!g_view)
        {
            Emit("[cloverdih] debug: capture map failed\n");
            return;
        }

        MEMORY_BASIC_INFORMATION info = {};
        if (VirtualQuery(g_view, &info, sizeof(info)) != 0)
        {
            g_viewSize = info.RegionSize;
        }
        if (g_viewSize > 4096)
        {
            g_viewSize = 4096;
        }

        if (g_viewSize < sizeof(DWORD) + 2)
        {
            Emit("[cloverdih] debug: capture buffer too small\n");
            return;
        }

        g_running = true;
        g_reader = std::thread(ReaderLoop);
        g_started = true;
    }

    void StopListener()
    {
        if (!g_started)
        {
            return;
        }

        g_running = false;
        if (g_reader.joinable())
        {
            g_reader.join();
        }

        if (g_view)
        {
            UnmapViewOfFile(g_view);
            g_view = nullptr;
        }
        g_viewSize = 0;
        if (g_mapping)
        {
            CloseHandle(g_mapping);
            g_mapping = nullptr;
        }
        if (g_readyEvent)
        {
            CloseHandle(g_readyEvent);
            g_readyEvent = nullptr;
        }
        if (g_dataEvent)
        {
            CloseHandle(g_dataEvent);
            g_dataEvent = nullptr;
        }

        g_started = false;
    }

    void OpenConsole()
    {
        if (g_console)
        {
            return;
        }

        if (!AllocConsole())
        {
            return;
        }

        FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stdout);
        freopen_s(&stream, "CONOUT$", "w", stderr);
        freopen_s(&stream, "CONIN$", "r", stdin);

        SetConsoleOutputCP(CP_UTF8);
        SetConsoleTitleW(L"cloverdih - debug cmd");

        const HWND console = GetConsoleWindow();
        if (console)
        {
            SetForegroundWindow(console);
        }

        const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
        if (output && output != INVALID_HANDLE_VALUE)
        {
            DWORD mode = 0;
            if (GetConsoleMode(output, &mode))
            {
                SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
        }

        g_console = true;
    }

    void CloseConsole()
    {
        if (!g_console)
        {
            return;
        }

        std::lock_guard<std::mutex> guard(g_writeLock);
        fflush(stdout);
        fflush(stderr);
        g_console = false;
        FreeConsole();
    }
}

    void Initialize()
    {
        g_console = false;
        g_started = false;
    }

    void Shutdown()
    {
        StopListener();
        CloseConsole();
    }

    bool Enabled()
    {
        return g_console;
    }

    void SetEnabled(bool value)
    {
        if (value == g_console)
        {
            return;
        }

        if (value)
        {
            OpenConsole();
            Emit("[cloverdih] debug cmd enabled\n");
            StartListener();
        }
        else
        {
            Emit("[cloverdih] debug cmd disabled\n");
            StopListener();
            CloseConsole();
        }
    }

    void Line(const char* fmt, ...)
    {
        char message[1024] = {};
        va_list args;
        va_start(args, fmt);
        vsnprintf_s(message, sizeof(message), _TRUNCATE, fmt, args);
        va_end(args);

        if (!g_console)
        {
            return;
        }

        char line[1100] = {};
        _snprintf_s(line, sizeof(line), _TRUNCATE, "%s%s\n", kPrefix, message);
        Emit(line);
    }
}
