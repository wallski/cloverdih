#pragma once

namespace Debug {

    void Initialize();
    void Shutdown();

    bool Enabled();
    void SetEnabled(bool value);

    void Line(const char* fmt, ...);
}
