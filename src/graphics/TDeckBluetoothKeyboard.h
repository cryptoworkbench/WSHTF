#pragma once

#include <cstdint>

namespace TDeckBluetoothKeyboard
{
void start();
void stop();
bool isActive();
bool isConnected();
void sendKey(uint32_t key);
} // namespace TDeckBluetoothKeyboard
