#pragma once
#include "../core/monitor.hpp"
#include <memory>
namespace sysmon {
class AmdSensors {
public:
    AmdSensors();
    ~AmdSensors();
    AmdSensors(const AmdSensors&)=delete;
    AmdSensors& operator=(const AmdSensors&)=delete;
    void Collect(Snapshot&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
