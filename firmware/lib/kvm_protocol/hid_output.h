#pragma once

#include <cstddef>
#include <cstdint>

#include "protocol.h"

namespace kvm {

// HID 輸出抽象介面：實機由 HidManager 實作，本機單元測試由 Mock 實作。
class IHidOutput {
 public:
  virtual ~IHidOutput() = default;
  virtual void sendAbsMouse(const AbsMouseState& state) = 0;
  virtual void sendKeyboard(const KeyboardReport& report) = 0;
  virtual void releaseAll() = 0;
};

// 回應封包抽象介面（供 Ping/Pong 回傳給前端）。
class IPacketResponder {
 public:
  virtual ~IPacketResponder() = default;
  virtual void sendBinary(const uint8_t* data, size_t len) = 0;
};

}  // namespace kvm
