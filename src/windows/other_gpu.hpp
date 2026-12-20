#pragma once
#include "../core/monitor.hpp"
namespace sysmon {
class AdditionalGpuSensors {
public:
    AdditionalGpuSensors();
    ~AdditionalGpuSensors();
    void Collect(Snapshot& snapshot);
private:
    struct State;
    std::unique_ptr<State> state_;
};
}
