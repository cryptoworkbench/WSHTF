#pragma once

#include <cstdint>

namespace TDeckBluetoothKeyboard
{
void start();
void stop();
bool isActive();
bool isConnected();
// Connections made since boot
uint32_t connectionCount();
void sendKey(uint32_t key);
} // namespace TDeckBluetoothKeyboard
