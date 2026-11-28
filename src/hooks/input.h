#pragma once

#include <windows.h>

namespace InputBlock {

    bool Install();
    void SetBlocked(bool blocked);
    void Shutdown();
}
