#pragma once
#include "../core/monitor.hpp"
#include <span>
namespace sysmon {
std::vector<Group> ParseSmbios(std::span<const uint8_t> table);
void DiscoverSmbios(Inventory& inventory);
}
