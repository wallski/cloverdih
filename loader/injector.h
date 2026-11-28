#pragma once

#include <string>

namespace Injector {

    enum class State {
        Idle,
        Searching,
        Injecting,
        Injected,
        Failed
    };

    void Start();
    void Reset();
    State GetState();
    std::string Status();
    std::string Detail();
    bool Busy();
}