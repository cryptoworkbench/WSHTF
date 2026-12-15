#pragma once

#include <cstdint>

namespace TDeckBluetoothKeyboard
{
void start();
void stop();
bool isActive();
bool isConnected();
// Computers or phones connected right now
uint32_t connectionCount();
// The last pairing or encryption failed (cleared when one succeeds or the keyboard starts again)
bool pairingFailed();
void sendKey(uint32_t key);
} // namespace TDeckBluetoothKeyboard
