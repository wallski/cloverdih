#pragma once

namespace Log {
    void Init();
    void Shutdown();
    void Info(const char* fmt, ...);
    void Error(const char* fmt, ...);
}
