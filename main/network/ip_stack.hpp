#pragma once

#include <cstdint>

namespace ip_stack {

// True once a network interface exists. Before that the TCP/IP stack is not
// running and socket calls fault rather than fail.
bool up();

// Starts counting the addresses network interfaces get, from any provider. Needs
// the event loop a network provider creates, and counts nothing without one.
void count_addresses();

// How many addresses interfaces have got since count_addresses(). Wraps around.
std::uint32_t address_count();

}  // namespace ip_stack
