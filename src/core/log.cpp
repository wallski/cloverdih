#include "log.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace Log {

    static FILE* g_file = nullptr;
    static CRITICAL_SECTION g_lock;

    static void Open()
    {
        char tempPath[MAX_PATH] = {};
        DWORD len = GetTempPathA(MAX_PATH, tempPath);
        if (len == 0 || len >= MAX_PATH)
        {
            return;
        }

        std::string full = std::string(tempPath) + "cloverdih.log";
        fopen_s(&g_file, full.c_str(), "w");
    }

    static void WriteLine(const char* prefix, const char* fmt, va_list args)
    {
        EnterCriticalSection(&g_lock);

        char buffer[2048] = {};
        vsnprintf_s(buffer, sizeof(buffer), _TRUNCATE, fmt, args);

        char line[2304] = {};
        _snprintf_s(line, sizeof(line), _TRUNCATE,
            "[cloverdih] %s%s\n", prefix, buffer);

        OutputDebugStringA(line);

        if (g_file)
        {
            fputs(line, g_file);
            fflush(g_file);
        }

        LeaveCriticalSection(&g_lock);
    }

    void Init()
    {
        InitializeCriticalSection(&g_lock);
        Open();
    }

    void Shutdown()
    {
        EnterCriticalSection(&g_lock);
        if (g_file)
        {
            fclose(g_file);
            g_file = nullptr;
        }
        LeaveCriticalSection(&g_lock);
        DeleteCriticalSection(&g_lock);
    }

    void Info(const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WriteLine("", fmt, args);
        va_end(args);
    }

    void Error(const char* fmt, ...)
    {
        va_list args;
        va_start(args, fmt);
        WriteLine("ERROR: ", fmt, args);
        va_end(args);
    }
}
