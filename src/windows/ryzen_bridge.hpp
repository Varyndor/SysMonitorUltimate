#pragma once
#include "../core/monitor.hpp"

namespace sysmon {
// Isolated, optional bridge to the SDK already installed by the user.
// The vendor libraries remain on the local computer.
class RyzenBridge {
public:
    RyzenBridge();
    ~RyzenBridge();
    RyzenBridge(const RyzenBridge&) = delete;
    RyzenBridge& operator=(const RyzenBridge&) = delete;
    std::vector<Reading> Sample(std::stop_token stop);
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
